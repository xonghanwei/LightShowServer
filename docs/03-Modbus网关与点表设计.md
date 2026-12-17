# Modbus 网关与控制点表设计

版本：v0.1　日期：2026-12-16  
参考来源：`D:\TraeCode\CommunicationTool`（`examples/rtu-gateway-tester/ServerConfig.h/.cpp`、`ServerGateway.*`、`ServerIo.*`、`DownlinkLink.*`、`GatewayMqttBridge.*`、`bin/gateway-config.json`、`docs/gateway-server-使用说明.md`）  
关联文档：[01-开发文档.md](01-开发文档.md) 第 7、13 章

---

## 1. 设计目标

1. 每个队列绑定一个网关；事件的触发内容（`EventPayload`）经**控制点表**转换成网关指令。
2. 网关负责协议转换：把逻辑点位读写转换为对应下联端口的 Modbus 帧。
3. 控制点表是**事件内容与物理设备之间的唯一映射层**，事件不直接持有寄存器地址。
4. 完全兼容 CommunicationTool 的 `gateways[] / downlinkPorts[] / io.points[]` 配置语义；在此之上增加 LightShow 的队列/事件字段。
5. 下联端口支持 `TCP / UDP / WebSocket / MQTT(可选)`；其中 AI/AO/DI/DO 点位端口固定使用 Modbus TCP（与参考项目一致）。

---

## 2. 网关对象结构（分层）

```
IGateway（抽象）
 ├─ identity: id / name / enabled / protocol
 ├─ lifecycle: open() / close() / state()
 ├─ pointTable(): ControlPointTable*     ← 控制点表
 ├─ submit(Command) -> CommandResult（异步）
 └─ signals: commandSent / commandFailed / stateChanged

ModbusGateway : IGateway
 ├─ uplinkType / uplinkParams             ← 上联链路（控制入口）
 ├─ downlinkPorts: QVector<DownlinkPortSpec>
 ├─ scheduler: 单通道串行作业队列（gw-<id>）
 ├─ ServerIo 帧编解码：MBAP / RTU + CRC16
 └─ transactionId：每网关自增（跳过 0）

（后续）DmxGateway / ArtNetGateway / CustomGateway
```

### 2.1 核心结构对照（复用参考项目）

| 本项目的结构 | 参考项目对应 | 说明 |
| --- | --- | --- |
| `GatewaySpec` | `ServerGatewaySpec` | sn/name/number/enabled/plugin/link/uplink/downlink/commands/triggers/io |
| `DownlinkPortSpec` | `DownlinkPortConfig` | name/type/protocol/params（按 `<type>/<protocol>` 分组） |
| `ControlPointSpec` | `ServerIoPointSpec` | 点位：kind/address/port/writable/scale/offset/unit/dataType/wordOrder/bitIndex |
| `ControlPointTableSpec` | `ServerIoSpec` | enabled/transport/slaveId/timeoutMs/intervalMs/points |
| `CommandSpec` | `ServerCommandSpec` | id/title/command/format/超时/downlink |
| `TriggerSpec` | `ServerTriggerSpec` | 插件事件→动作规则（保留兼容） |

类型与枚举完全对齐：

```cpp
enum class IoKind { DI, DO, AI, AO };
enum class IoDataType { Bit, U16, I16, U32, I32, F32, F64 };
enum class IoWordOrder { Abcd, Cdab, Badc, Dcba };  // 四种变换均自逆
enum class PointAction { Read, Write, Pulse };
```

---

## 3. 控制点表结构（核心）

### 3.1 `ControlPointSpec`（单点）

| 字段 | 类型 | 默认 | 说明 |
| --- | --- | --- | --- |
| `name` | QString | 必填 | 点位唯一名，事件 `targetPoint` 按此匹配 |
| `kind` | IoKind | DI | DI/DO/AI/AO；决定 Modbus 功能码 |
| `address` | int | 0 | 数据区零基地址（0~65535） |
| `port` | QString | 空 | 非空=由同名下联 AI/AO/DI/DO 端口承载；空=上联链路 |
| `writable` | bool | false | 仅 DO/AO 有效；只读点写入返回 4043 |
| `scale` | double | 1.0 | 工程量 = 原始值 × scale + offset |
| `offset` | double | 0.0 | 见上 |
| `unit` | QString | 空 | 工程单位（如 `℃`、`%`、`lux`） |
| `dataType` | IoDataType | U16 | Bit/U16/I16/U32/I32/F32/F64 |
| `wordOrder` | IoWordOrder | Abcd | 多寄存器字序 |
| `bitIndex` | int | 0 | dataType=Bit 时取第几位（0~15） |
| `decimals` | int | -1 | 上报取整位数，-1 不取整 |
| `deadband` | double | 0.0 | 上报死区（仅影响 changed 标志） |
| `category` | QString | 空 | LightShow 扩展：事件分类归属（light/power/...） |
| `tags` | QStringList | 空 | LightShow 扩展：检索/逻辑分组标签 |

关键方法（与参考项目一致）：

```cpp
int registerCount() const;          // bit/u16/i16=1; u32/i32/f32=2; f64=4
bool isBitType() const;
bool isDigital() const;             // DI/DO
bool isWritableKind() const;        // DO/AO
double toEngineering(quint64 raw, bool *ok) const;
quint64 toRaw(double engineering, bool *ok) const;
```

### 3.2 `ControlPointTableSpec`（点表）

| 字段 | 类型 | 默认 | 说明 |
| --- | --- | --- | --- |
| `enabled` | bool | false | 未使能时 IO 请求返回 4092 |
| `transport` | QString | `uplink` | `uplink`=上联受理；`control`=控制监听受理 |
| `slaveId` | int | 1 | 从站地址，钳位 1~247 |
| `timeoutMs` | int | 1000 | 单点读写等待上限 |
| `intervalMs` | int | 5000 | 周期上报间隔（500~60000） |
| `points` | QVector<ControlPointSpec> | 空 | 点位列表，name 唯一 |

`ControlPointTable` 运行时类提供：

- `findPoint(name)`：不存在返回 `nullptr`；
- `registerCountOf(name)`、`isWritable(name)`；
- 工程值/原始值双向换算（含 wordOrder 变换）；
- 供 `ModbusGateway::submitIo()` 构造帧。

### 3.3 点位命名规范（建议）

```
<类型>.<设备>.<属性>[.<序号>]
例：light.dimmer.1、power.main.on、led.screen1.brightness、water.pump.2.speed
```

命名规范便于事件侧直接书写 `targetPoint`，也便于按 category 过滤展示。

---

## 4. 事件 → 指令转换规则

### 4.1 转换链

```
EventBase::buildPayload()
  → EventPayload { targetPoint, action, value, raw, delayMs, attributes }
  → IEventExecutor::execute(payload)
      → ControlPointTable::findPoint(targetPoint)
      → 权限/类型校验（只读点拒绝 4043；点位不存在 4042）
      → toRaw(value) / 使用 raw
      → ModbusGateway::submitIo(point, action, raw)
          → buildIoFrame()（MBAP 或 RTU）
          → scheduler 串行发送
          → parseIoResponse() 解析应答/异常
```

### 4.2 功能码映射（沿用参考项目 ServerIo）

| 点位类型 | 读功能码 | 写功能码 | 数据区 |
| --- | --- | --- | --- |
| DI | 0x02 | 不可写 | 离散输入 |
| DO | 0x01（线圈读） | 0x05（单线圈）/ 0x0F（多线圈） | 线圈 |
| AI | 0x04 | 不可写 | 输入寄存器 |
| AO | 0x03（保持寄存器读） | 0x06（单寄存器）/ 0x10（多寄存器） | 保持寄存器 |

### 4.3 工程值换算

- 写入：`raw = (engineering - offset) / scale`，按 dataType 拆分为寄存器，按 wordOrder 排列，范围 0~65535 校验。
- 读出：`engineering = raw × scale + offset`，按 decimals 取整。
- 字序（以 32 位为例）：`Abcd` = w1 w0；`Cdab` = w0 w1；`Badc` = 寄存器内交换字节；`Dcba` = 整体逆序。四种变换自逆，编解码共用。
- `raw` 字段非空时跳过换算，直接作为原始值发送（高级用法）。

### 4.4 事务与超时

- TCP 使用 MBAP 事务号，每网关自增并跳过 0；RTU 使用从站号 + 功能码 + CRC16（多项式 0xA001）。
- 等待时间 `waitMs = min(request.timeoutMs, table.timeoutMs)`。
- 点位声明 `port` 时，从该下联端口的 `params.slaveId` 取从站号（1~247，否则回落 `table.slaveId`）。
- 应答校验：CRC / MBAP 事务号 / 预期功能码 / 设备异常响应。

---

## 5. 配置契约（JSON）

### 5.1 完整示例（与参考项目兼容）

```json
{
  "schema": "lightshow-project",
  "version": 1,
  "project": { "id": "demo", "name": "演示项目", "durationMs": 86400000 },
  "clock": { "source": "internal", "externalSync": false },
  "gateways": [
    {
      "id": "gw-light",
      "name": "灯光网关",
      "number": 1,
      "enabled": true,
      "uplinkType": "Modbus TCP",
      "uplinkParams": { "Modbus TCP": { "host": "127.0.0.1", "port": 502 } },
      "downlinkPorts": [
        {
          "name": "lights",
          "type": "AI",
          "protocol": "Modbus TCP",
          "params": { "AI/Modbus TCP": {
            "host": "127.0.0.1", "port": 1502,
            "role": "Client", "slaveId": 1, "timeoutMs": 1000
          } }
        }
      ],
      "io": {
        "enabled": true,
        "transport": "control",
        "slaveId": 1,
        "timeoutMs": 1000,
        "points": [
          { "name": "light.dimmer.1", "kind": "AO", "address": 0,
            "port": "lights", "writable": true, "scale": 0.01,
            "offset": 0.0, "unit": "%", "dataType": "U16",
            "wordOrder": "Abcd", "category": "light" },
          { "name": "power.main.on", "kind": "DO", "address": 0,
            "writable": true, "dataType": "Bit", "bitIndex": 0,
            "category": "power" }
        ]
      }
    }
  ],
  "queues": [
    {
      "id": "q-light-1", "type": "light", "name": "主灯光", "color": "#3A7BD5",
      "gateway": "gw-light",
      "events": [
        { "id": "e1", "type": "light", "name": "开场亮灯", "timeMs": 5000,
          "color": "#FFD700",
          "payload": { "targetPoint": "light.dimmer.1", "action": "Write", "value": 80 } }
      ]
    }
  ]
}
```

### 5.2 配置读取规则（与参考项目一致）

- `downlinkPorts[].params` 支持按 `"<type>/<protocol>"` 分组；服务端读取时展平。
- `role == "Server"` 表示监听；其余（含缺省）为 Client。
- Client 主机/端口：`remoteHost/remotePort` 优先，回落 `host/port`。
- Server 监听：`listenHost/listenPort` 优先，回落 `host/port`，缺省 `0.0.0.0`。
- `slaveId` 不在 1~247 时回落到点表 `slaveId`。
- 非法/缺失点位（空 name、未知 kind/dataType）**跳过**并记录 WARN，不中断加载。
- `intervalMs` 钳位 500~60000；`bitIndex` 0~15；`decimals` -1~6；`deadband <= 0` 归零。

### 5.3 点表插件（可加载不同点表）

Modbus 点表以独立插件动态库存在，由 `QPluginLoader` 加载；同一进程可同时加载多个插件，并按网关配置顺序合并。

| 配置项 | 位置 | 说明 |
| --- | --- | --- |
| `plugins.pointTableSearchPaths` | 项目根 | 点表插件搜索路径（相对项目目录） |
| `gateways[].pointTablePlugins` | 网关 | 插件 id 或文件路径数组；按顺序加载，后者覆盖同名点位 |
| `gateways[].pointTablePlugin` | 网关 | 单插件兼容写法 |
| `--plugin <path>` | 命令行 | 启动前预加载插件文件或目录，可多次指定 |

内置示例插件：

| 插件 id | 动态库 | 内容 |
| --- | --- | --- |
| `standard` | `libls_points_standard.dll` / `.so` | 全部事件方法槽位 + 常用参数点位 |
| `demo` | `libls_points_demo.dll` / `.so` | `demo.json` 使用的两个点位 |

配置示例：

```json
{
  "plugins": { "pointTableSearchPaths": ["plugins"] },
  "gateways": [
    {
      "id": "gw-light",
      "pointTablePlugins": ["demo", "standard"],
      "io": { "enabled": true, "points": [] }
    }
  ]
}
```

插件接口位于 `core/include/lightshow/PointTablePlugin.h`，IID 为 `com.lightshow.LightShowServer.PointTablePlugin/1.0`。插件返回完整 `ControlPointTable`；加载失败、id 重复或类型不匹配会返回明确错误，项目加载中止并报告原因。运行时的 200 方法槽位点仍由 `EventMethodRegistry` 兜底注入，插件中存在同名点位时不覆盖插件定义。

---

## 6. 下联端口与协议适配

### 6.1 端口类型与协议矩阵

| 端口 type | 支持 protocol | 说明 |
| --- | --- | --- |
| 网口 | TCP Client / TCP Server / UDP / 透明传输 | 普通下联链路 |
| RS232 / RS485 | Modbus RTU / 透明传输 | 串口链路 |
| CAN | CANopen | 保留兼容 |
| AI / AO / DI / DO | **Modbus TCP** | 点位专用 IO 端口；role Client/Server |
| MQTT（后续插件） | MQTT | 主题映射为下联通道 |

### 6.2 本项目的协议扩展

在参考项目已有 TCP/UDP/串口/MQTT 的基础上，本项目新增：

| 协议 | 适配器 | 状态 |
| --- | --- | --- |
| TCP | `TcpAdapter`（QTcpSocket / QTcpServer） | P4 实现 |
| UDP | `UdpAdapter`（QUdpSocket） | P4 实现 |
| WebSocket | `WsAdapter`（Qt6 QWebSocket / QWebSocketServer） | P4 实现（Qt 6.12 已安装模块） |
| MQTT | `MqttAdapter`（QtMqtt） | 已启用：Qt 6.12.0 由官方源码构建安装 QtMqtt，CMake `MQTT support = ON` |

所有适配器实现 `IProtocolAdapter`：`open()/close()/send(QByteArray)/state()` + `bytesReceived/stateChanged` 信号。

### 6.3 事件分类到网关端口的映射

- 队列配置 `gateway` + 可选 `downlink` 指定下联端口；未指定时用点位的 `port` 字段。
- 一条事件的一个 payload 对应一次点位读写；复杂事件可在 `attributes.sequence` 中描述多条指令（`[{point, action, value, delayMs}]`），由执行器按序串行下发。

---

## 7. 调度、错误码与日志

### 7.1 串行作业队列

- 每网关一个调度通道 `gw-<id>`：入队 → 发送 → 等待应答/超时 → 解析 → 完成 → 下一作业。
- 不同网关互不阻塞；同一网关严格串行，保证设备指令顺序。
- 队列满/背压时立即返回拒绝码，不静默丢弃。
- TCP Server 角色多客户端时：广播请求、首个应答生效（已知限制，写入文档）。

### 7.2 错误码（与参考项目一致）

| 码 | 常量 | 含义 |
| --- | --- | --- |
| 0 | `kOk` | 成功 |
| 4001 | `kBadFrame` | 非法 JSON / HEX / Modbus 异常响应 |
| 4004 | `kGatewayNotFound` | 网关不存在 |
| 4005 | `kGatewayUnavailable` | 网关禁用 / 链路未打开 / 忙 |
| 4041 | `kCommandNotFound` | 指令/下联端口不存在 |
| 4042 | `kPointNotFound` | 点位名不存在 |
| 4043 | `kPointReadOnly` | 只读点或不可写 |
| 4081 | `kCallTimeout` | 指令调用超时 |
| 4082 | `kIoTimeout` | IO 超时 |
| 4091 | `kCanUnavailable` | CAN 驱动不可用 |
| 4092 | `kIoUnavailable` | IO 未使能/未配置/入口不匹配 |

LightShow 领域错误码（1001~3002）见文档 01 第 15 章；网关层错误码向上透传。

### 7.3 日志

- 每次指令记录：`gatewayId / point / action / rawValue / engineeringValue / ms / code`。
- 网关状态变化、协议断连、超时、点位跳过（WARN）均进入 `LogBus`，供控制台/文件/UI 日志子窗消费。

---

## 8. 配置校验与端口冲突

- 加载时收集本机资源占用：`serial:<port>`、`tcp-listen:<host:port>`、`udp:<port>`、`can:<name>`；重复占用报错并指出两个网关 id。
- TCP Client / MQTT 不占用本地监听资源。
- 点位 `port` 指向不存在的下联端口：加载期 WARN，运行期读写返回 4041。
- 点位 `port` 指向非 AI/AO/DI/DO 端口：4041 + WARN。
- 队列 `gateway` 指向不存在的网关：项目加载失败（1004）。

---

## 9. 验证方案

### 9.1 单元测试
- 点表解析：默认值、字段钳位、非法点位跳过；wordOrder 四种组织换算；寄存器数量。
- 帧编解码：FC01/02/03/04/05/06/10/0F；MBAP 事务号；RTU CRC16；异常响应。
- 换算：scale/offset/bitIndex/decimals/deadband。
- 校验：端口冲突、点位不存在、只读点写入。

### 9.2 端到端（本机回环，不依赖真实设备）
1. 临时 Python/C# Modbus TCP 从站监听 `127.0.0.1:1502`，对 FC06 写单寄存器返回正常应答。
2. 启动 `lightshow-server --project build/e2e.json`。
3. 外部控制发送 `start`；时钟到 5000ms 时断言从站收到写 `light.dimmer.1 = 80`（raw=8000，scale=0.01）。
4. 负例：点位名不存在 → 4042；只读点写入 → 4043；端口关闭 → 4005；超时 → 4082。
5. 兼容性：配置文件中不含 `port` 的点位仍按上联路径读写，行为不变。

### 9.3 验收记录
测试命令、结果、临时文件清理情况写入 P4 阶段验收记录；临时配置/脚本不得进入仓库。
