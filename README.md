# LightShowServer

灯光演出控制系统 —— 以 **24 小时时间轴** 为基准，按队列调度事件、通过 Modbus 网关下发指令的无窗体服务 + QML 桌面界面。

> 项目原始需求与设计草图见 [`项目目的.txt`](项目目的.txt)；完整设计说明见 [`docs/`](docs/)。

---

## 核心特性

| 能力 | 说明 |
| --- | --- |
| **时间轴调度** | 全局时钟以毫秒为单位比对各队列事件，到点即触发；支持内置时钟与外部时间戳同步 |
| **队列 / 事件分层** | 每个队列一个独立线程；队列类型决定可容纳的事件类型，不匹配在运行时强校验拒绝 |
| **类型抽象层** | 灯光、音响、电源、机械、水火特效、LED 屏等通过注册表扩展，新增类型无需改动核心逻辑 |
| **Modbus 网关** | 每个队列对应一个网关实例（TCP / UDP / WebSocket / MQTT），控制点表以插件加载 |
| **项目化配置** | 项目 JSON 是唯一事实来源，打开即还原队列、事件、时间轴与网关配置 |
| **外部控制** | 行 JSON 信封经 TCP / UDP / WebSocket 下发，控制时钟启停 |
| **双机热备** | 主备心跳、优先级选举与切换 |
| **插件机制** | 点表、事件、队列三类插件可按 id 或目录动态加载 |

---

## 目录结构

```
LightShowServer/
├── core/          LightShowCore 静态库：领域模型、抽象接口、序列化、通信适配
├── app/           lightshow-server.exe：无窗体服务入口（CLI）
├── ui/            lightshow-ui.exe：QML 桌面界面 + UiViewModel
├── plugins/       点表 / 事件 / 队列插件（示例实现）
├── tests/         tst_core / tst_viewmodel / tst_ui 三套自动化测试
├── docs/          开发文档、步骤、Modbus 与点表设计
├── examples/      可直接运行的演示项目 JSON
└── 项目目的.txt     原始需求与设计草图
```

分层职责：

```
表现层    QML UI（UiViewModel / 快照 DTO / 信号桥）
   ↓
应用门面  ShowApplication：项目装载 │ 时钟控制 │ 外部控制 │ 热备 │ 日志
   ↓
领域层    ClockController │ QueueRuntime×N │ ModbusGateway │ ProjectSerializer
   ↓
抽象层    IQueue │ IEvent │ IClockSource │ IGateway │ IControlServer │ ShowTypeRegistry
   ↓
适配层    Modbus 帧编解码 │ ControlPointTable │ TCP/UDP/WebSocket/MQTT
```

---

## 环境依赖

| 项目 | 要求 |
| --- | --- |
| Qt | **6.x**（开发与验证环境为 6.12.0 / MinGW-w64），必需组件：`Core` `Gui` `Network` `SerialBus` `WebSockets` `Test` |
| 可选组件 | `Mqtt`（外部控制的 MQTT 适配，未安装自动禁用）、`Qml` `Quick` `QuickControls2`（缺失则跳过 UI 目标） |
| 编译器 | Windows 主用 **MinGW-w64**（MSVC 为可选兼容目标）；Linux 用 GCC/Clang，源码不含 Windows 专有 API |
| 构建工具 | CMake ≥ 3.20、Ninja |

---

## 快速开始

### 1. 配置与构建（Windows / MinGW-w64）

```bash
export PATH="/c/Qt/6.12.0/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:$PATH"
unset QT_PLUGIN_PATH          # 残留的 Qt 5 插件路径会导致 Qt 6 程序启动失败

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="C:/Qt/6.12.0/mingw_64"
cmake --build build -j 6
```

CMake 启动时会打印主编译器与 MQTT 支持情况：

```
LightShowServer: 主编译器 = MinGW-w64 13.x (Windows)
LightShowServer: Qt 6.12.0, MQTT support = ON
```

### 2. 运行测试

```bash
ctest --test-dir build --output-on-failure
```

### 3. 部署运行目录（Windows）

把可执行文件、插件、QML 与 Qt/MinGW 运行时集中到源码树 `bin/`：

```bash
cmake --build build --target deploy-runtime
```

### 4. 启动

```bash
# 无窗体服务：加载项目并监听外部控制端口
bin/lightshow-server.exe --project examples/demo.json --control tcp://0.0.0.0:19000

# 图形界面
bin/lightshow-ui.exe
```

无窗体服务的常用参数：

| 参数 | 说明 |
| --- | --- |
| `-p, --project <path>` | 项目配置文件路径 |
| `--control <url>` | 外部控制监听地址，如 `tcp://0.0.0.0:19000`（支持 tcp / udp / ws） |
| `--start` | 加载项目后立即开始时钟 |
| `--plugin <path>` | 预加载插件文件或目录，自动识别点表/事件/队列（可多次指定） |
| `--event-plugin` / `--queue-plugin` | 仅预加载指定类型的插件 |
| `--log <path>` | 日志文件路径 |

---

## 核心概念

- **时间轴**：24 小时制绝对时刻。事件以毫秒偏移定位，跨零点由时钟统一处理；表演区间（开始/结束表演时间）决定哪些事件参与触发。
- **队列**：`IQueue` 接口 + `QueueBase` 实现，每个队列独占一个线程，在线程内做触发比对。队列可整体横向伸缩、拖动排序，属性含名称、颜色、启用状态、轨道长度。
- **事件**：`IEvent` 接口，带名称、颜色、触发时刻与触发内容（`EventPayload`）。事件类型必须与所属队列类型匹配。
- **网关**：`IGateway` 接口，`ModbusGateway` 为默认实现，按队列解析所属网关；控制点表由点表插件提供，`ModbusGateway` 负责帧编解码与指令下发（TCP / UDP / WebSocket / MQTT 走 `IProtocolAdapter`）。
- **项目文件**：JSON，`schema = lightshow-project`、`version = 1`。包含项目元信息（名称、时间制、创建/更新时间、表演区间）、时钟、插件、网关、队列与事件。加载时按注册表与工厂重建全部组件；类型未注册的队列会被跳过并记录，不影响项目其余内容。

---

## 扩展指南

新增队列/事件类型或点表时，按下列路径接入：

1. 在 `core/` 中继承对应抽象接口，实现类型专属行为；
2. 在 `ShowTypeRegistry` 注册类型 id 与描述符（队列类型 → 可容纳的事件类型）；
3. 点表、事件、队列插件在 `plugins/` 下按 `pointtable` / `event` / `queue` 子目录新增，`CMakeLists.txt` 里用 `add_point_table_plugin` / `add_event_plugin` / `add_queue_plugin` 包装函数注册；
4. 插件可在运行时按 id 或目录动态加载，项目文件也能声明自身依赖的插件。

> 事件方法的槽位与点表映射见 [`docs/04-事件方法与控制点表映射设计.md`](docs/04-事件方法与控制点表映射设计.md)。

---

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [`docs/01-开发文档.md`](docs/01-开发文档.md) | 总体架构、类型抽象层、队列/事件/时钟/网关分层、线程模型、错误码 |
| [`docs/02-开发步骤.md`](docs/02-开发步骤.md) | 分阶段开发计划与验收标准 |
| [`docs/03-Modbus网关与点表设计.md`](docs/03-Modbus网关与点表设计.md) | Modbus 帧格式、控制点表结构、网关运行时 |
| [`docs/04-事件方法与控制点表映射设计.md`](docs/04-事件方法与控制点表映射设计.md) | 200 个事件方法槽位与点表映射规则 |
| [`项目目的.txt`](项目目的.txt) | 原始需求与 UI 设计草图 |

---

## 约定

- **接口先行**：队列、事件、时钟、网关、外部控制均先定义抽象接口再给默认实现，业务只依赖接口。
- **配置驱动**：项目 JSON 是唯一事实来源。
- **领域/表现分离**：core 只发信号与提供快照 DTO，UI 不反向操作领域对象内部状态。
- **文件写入下沉 C++**：QML 只传路径，路径拼接、写盘、校验都在后端完成。
- **属性 schema 单一来源**：项目属性由 `Project::propertySchema()` 定义，卡片属性行与属性页共用同一份字段。
