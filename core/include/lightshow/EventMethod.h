#ifndef LS_EVENTMETHOD_H
#define LS_EVENTMETHOD_H

#include "Common.h"
#include "Gateway.h"

#include <QHash>
#include <QList>
#include <QVariantMap>
#include <QVector>

namespace ls {

/** 每类事件固定 200 个方法槽；前 20 个为固定方法，21~200 为扩展预留。 */
constexpr int kEventMethodSlots = 200;
constexpr int kFixedEventMethodSlots = 20;
constexpr int kEventMethodAddressStride = 200;

/** 事件方法槽位映射：地址从 1 开始，每类事件占 200 个地址。 */
int eventMethodBaseAddress(const QString &typeId, bool *ok = nullptr);

/** 协议名 → 方法名：程序配置里的协议（Modbus TCP / ArtNet / 通用）落到具体方法。 */
QString protocolMethodName(const QString &protocol);
int eventMethodAddress(const QString &typeId, int slot, bool *ok = nullptr);
QString methodSlotPointName(const QString &typeId, int slot);
QStringList eventMethodTypeIds();

/** 点位绑定的取值类型：数值走 scale/offset 换算，字符串走 UTF-8 寄存器块。 */
enum class BindingValueType { Numeric, String };

/** 事件方法的报文构造方式。 */
enum class EventFrameKind {
    Point,      // 默认：按点位绑定组装 Modbus 帧
    ArtNetDmx,  // ArtNet：按 ArtDMX 报文组织，数据段留空由外部输入
    RawHex,     // 通用：事件内容就是填入的若干十六进制字节
};
QString bindingValueTypeToString(BindingValueType type);
BindingValueType bindingValueTypeFromString(const QString &text, bool *ok = nullptr);

/**
 * 事件方法到点位的单条绑定。
 * valueExpr 支持：params.<key>、params.<key> ? 1 : 0、strlen(params.<key>)+1、1/0。
 * pointName 支持占位符：{N}=channel/screen/zone，{I}=input，{O}=output。
 */
struct PointBinding {
    QString pointName;
    PointAction action = PointAction::Write;
    QString valueExpr;
    BindingValueType valueType = BindingValueType::Numeric;
    /** 寄存器地址来自参数（如 "params.address"）：协议级配置可改写 Modbus 起始地址。 */
    QString addressExpr;
    /** 从机地址来自参数（如 "params.slave"）：覆盖网关点表里的默认从机地址。 */
    QString slaveExpr;
    /** 功能码来自参数（如 "params.function"）：覆盖按点位类型推导的功能码。 */
    QString functionCodeExpr;
    /** 协议来自参数（如 "params.transport"）：Modbus TCP / Modbus RTU。 */
    QString transportExpr;
    /** 按 FC16（写多个寄存器）下发：即使只写 1 个寄存器也用 0x10，与设备协议一致。 */
    bool blockWrite = false;

    QString resolvePointName(const QVariantMap &params) const;
};

/** 方法定义：参数 schema + 有序点位绑定 + 200 槽位元数据。 */
struct EventMethodSpec {
    QString typeId;
    QString method;
    QString displayName;
    int slot = 0;                   // 1~200，事件内的方法槽位号
    bool reserved = false;          // true=固定/扩展预留槽，仅提供方法触发点
    bool withoutTriggerPoint = false; // true=不追加槽位触发点（协议级方法自己就是触发动作）
    QVariantMap params;             // 参数名 -> {type,required,min,max,default,unit}
    QList<PointBinding> bindings;
    EventFrameKind frameKind = EventFrameKind::Point;   // 非 Point：报文不经过点位

    bool isValid() const
    {
        if (method.isEmpty())
            return false;
        // 直接构造报文的方法（ArtNet / 通用十六进制）没有点位绑定。
        return !bindings.isEmpty() || frameKind != EventFrameKind::Point;
    }
};

/** 全局事件方法注册表（内置事件方法表，每类事件 200 个槽位）。 */
class EventMethodRegistry {
public:
    static EventMethodRegistry &instance();

    void registerMethod(const QString &typeId, const EventMethodSpec &spec);
    bool contains(const QString &typeId, const QString &method) const;
    QStringList methods(const QString &typeId) const;
    EventMethodSpec find(const QString &typeId, const QString &method) const;
    EventMethodSpec findBySlot(const QString &typeId, int slot) const;
    int slotOf(const QString &typeId, const QString &method) const;
    bool isReservedSlot(const QString &typeId, int slot) const;
    QVariantMap paramSchema(const QString &typeId, const QString &method) const;

    /** 生成某类事件的 200 个方法槽位点；地址从事件基址开始连续分配。 */
    ControlPointTable buildMethodPointTable(const QString &typeId) const;
    QHash<QString, ControlPointTable> buildAllMethodPointTables() const;

    /** 把某类事件的方法槽位点追加到现有点表（同名点位不重复添加）。 */
    void appendMethodPoints(ControlPointTable *table, const QString &typeId) const;

    /** 校验参数必填项与范围；非法返回 GwBadFrame(4001)。 */
    int validateParams(const EventMethodSpec &spec, const QVariantMap &params) const;

    /** 所有已注册方法的类型 id（内置类型 + 插件提供的类型）。 */
    QStringList typesWithMethods() const;

    /** 注册 docs/04 方法表，并把剩余槽位填充为固定预留/扩展预留。 */
    void registerBuiltins();

    /** 为某个事件类型补齐 200 个方法槽位（插件提供的方法也走这里）。 */
    void fillSlotsFor(const QString &typeId);

    /** 为某个事件类型注册通用方法（ArtNet 报文 / 通用十六进制报文）。 */
    void registerCommonMethods(const QString &typeId);

    /**
     * 统一协议：程序配置项决定所有事件用哪种协议（Modbus / ArtNet / 通用），
     * 事件自己不再各选各的。存的是方法名（writeMultipleRegisters / artnetDmx / rawHex）。
     */
    void setEventProtocol(const QString &method) { m_eventProtocol = method; }
    QString eventProtocol() const { return m_eventProtocol; }

private:
    EventMethodRegistry() { registerBuiltins(); }

    QHash<QString, QList<EventMethodSpec>> m_methods;
    QString m_eventProtocol = QStringLiteral("writeMultipleRegisters");   // 统一协议（方法名）
};

/** UTF-8 字符串 -> 连续 U16 寄存器（高字节在前，含结尾 \0）。 */
QVector<quint16> encodeModbusString(const QString &text, int registerCount,
                                    bool *ok = nullptr, int *byteCount = nullptr);
QString decodeModbusString(const QVector<quint16> &registers, int byteCount);

struct EventExecutionResult {
    int code = Ok;                  // 第一个失败码；全部成功为 Ok
    int slot = 0;                   // 实际执行的方法槽位号
    QList<CommandResult> commands;  // 按 bindings / sequence 声明顺序产生
};

/**
 * 方法执行器：方法 -> 点表 -> Modbus 帧。
 * table 为空或点位缺失时返回明确错误码，不静默丢弃。
 */
class EventMethodExecutor {
public:
    EventMethodExecutor(IGateway *gateway, const ControlPointTable *table);

    EventExecutionResult execute(const QString &typeId, const EventPayload &payload) const;
    EventExecutionResult executeBySlot(const QString &typeId, int slot,
                                       const QVariantMap &params = QVariantMap()) const;

private:
    int executeOne(const QString &typeId, const QString &method, const QVariantMap &params,
                   QList<CommandResult> &commands, int *slot = nullptr) const;
    /** 直接构造报文的方法：ArtNet / 通用十六进制字节。 */
    int executeRawFrame(const EventMethodSpec &spec, const QVariantMap &params,
                        QList<CommandResult> &commands) const;

    IGateway *m_gateway = nullptr;
    const ControlPointTable *m_table = nullptr;
};

} // namespace ls

#endif // LS_EVENTMETHOD_H
