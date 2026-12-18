#ifndef LS_COMMON_H
#define LS_COMMON_H

#include "ErrorCodes.h"
#include "UiModel.h"

#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

#include <memory>

namespace ls {

enum class ShowTypeId {
    AudioVideo,
    Power,
    Light,
    Sound,
    Laser,
    Mechanical,
    Water,
    LedScreen,
    Custom
};

QString showTypeIdToString(ShowTypeId id);
ShowTypeId showTypeIdFromString(const QString &text, bool *ok = nullptr);
QString showTypeDisplayName(ShowTypeId id);
/** 事件分类：UI 按此把事件卡片分组（每个分类一个页签）。 */
QString showTypeCategory(ShowTypeId id);
QColor defaultColorFor(ShowTypeId id);
QStringList builtinTypeIds();

enum class ClockState { Stopped, Running, Paused };
QString clockStateToString(ClockState state);

enum class IoKind { DI, DO, AI, AO };
enum class IoDataType { Bit, U16, I16, U32, I32, F32, F64 };
enum class IoWordOrder { Abcd, Cdab, Badc, Dcba };
enum class PointAction { Read, Write, Pulse };

IoKind ioKindFromString(const QString &text, bool *ok = nullptr);
QString ioKindToString(IoKind kind);
IoDataType ioDataTypeFromString(const QString &text, bool *ok = nullptr);
QString ioDataTypeToString(IoDataType type);
IoWordOrder ioWordOrderFromString(const QString &text, bool *ok = nullptr);
QString ioWordOrderToString(IoWordOrder order);
PointAction pointActionFromString(const QString &text, bool *ok = nullptr);
QString pointActionToString(PointAction action);

/** 事件触发内容：与通信解耦，由执行器经控制点表转换为网关指令。 */
struct EventPayload {
    QString method;                     // 事件方法 id，如 play / cuePlay / setInput
    int methodSlot = 0;                 // 方法槽位 1~200；设置后优先于 method
    QVariantMap params;                 // 方法参数，与 EventMethodSpec.params 对应
    QString targetPoint;                // 兼容旧版单指令事件
    PointAction action = PointAction::Write;
    QVariant value;
    QVariant raw;
    int delayMs = 0;
    QVariantMap attributes;             // 兼容字段：method/params 可镜像到这里
    QVariantList sequence;              // 多方法序列：[{method,params}, ...]，兼容 [{point,action,value}]

    QJsonObject toJson() const;
    static EventPayload fromJson(const QJsonObject &obj);
};

/** 供 UI / Web 绑定的只读快照，不暴露领域对象内部指针。 */
struct EventSnapshot {
    QString id;
    QString name;
    QString typeId;
    QColor color;
    qint64 triggerTimeMs = 0;
    EventPayload payload;
    bool enabled = true;                // 使能：未使能的事件不触发
    bool triggerable = true;            // 可触发：关闭时灰显且不触发，独立于使能
    bool triggered = false;             // 运行态：本轮是否已触发（不写入项目文件）
    UiVisualSpec ui;                 // 事件卡片的可视属性（UI/Web 直接消费）
};

struct QueueSnapshot {
    QString id;
    QString name;
    QString typeId;
    QColor color;
    ClockState state = ClockState::Stopped;
    qint64 currentMs = 0;
    bool enabled = true;               // 使能：未使能的队列不触发任何事件
    QList<EventSnapshot> events;
    UiVisualSpec ui;                 // 队列轨道的可视属性（UI/Web 直接消费）
};

/** 网关指令请求。 */
struct CommandRequest {
    QString gatewayId;
    QString point;
    PointAction action = PointAction::Write;
    QVariant value;
    QVariant raw;
    QVector<quint16> registers;         // 非空=显式寄存器块（字符串/多点写入，使用 FC10）
    int address = -1;                    // >=0 时覆盖点位地址（协议级配置的 Modbus 起始地址）
    int slaveId = -1;                    // >=0 时覆盖网关点表里的从机地址
    int functionCode = 0;                // >0 时覆盖按点位类型推导的功能码
    QString transport;                    // 非空=按此协议组帧（Modbus TCP / Modbus RTU）
    QByteArray rawFrame;                  // 非空=直接发送这些字节（ArtNet / 通用十六进制报文）
    int timeoutMs = 1000;
};

struct CommandResult {
    int code = Ok;
    QString message;
    QByteArray frame;      // 实际发出的字节（便于诊断/测试）
    qint64 elapsedMs = 0;
};

QString colorToString(const QColor &color, const QColor &fallback = QColor("#333333"));
QColor colorFromString(const QString &text, const QColor &fallback = QColor("#333333"));

/** 校验并格式化 24h 毫秒时间。 */
bool isValidTimeMs(qint64 ms, qint64 durationMs);
QString formatTimeMs(qint64 ms);

} // namespace ls

Q_DECLARE_METATYPE(ls::EventPayload)
Q_DECLARE_METATYPE(ls::EventSnapshot)
Q_DECLARE_METATYPE(ls::QueueSnapshot)

#endif // LS_COMMON_H
