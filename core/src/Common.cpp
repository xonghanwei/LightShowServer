#include "lightshow/Common.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>

namespace ls {

const char *errorText(int code)
{
    switch (code) {
    case Ok: return "OK";
    case ErrProjectInvalid: return "项目文件无效";
    case ErrTypeNotRegistered: return "类型未注册";
    case ErrEventTypeMismatch: return "事件类型与队列类型不匹配";
    case ErrGatewayNotFound: return "网关不存在";
    case ErrClockInvalid: return "时钟源无效";
    case ErrControlBadCommand: return "控制命令非法";
    case ErrControlDisabled: return "控制协议未启用";
    case GwBadFrame: return "Modbus 帧错误";
    case GwGatewayNotFound: return "网关不存在";
    case GwGatewayUnavailable: return "网关不可用";
    case GwCommandNotFound: return "指令/端口不存在";
    case GwPointNotFound: return "点位不存在";
    case GwPointReadOnly: return "点位只读";
    case GwCallTimeout: return "指令超时";
    case GwIoTimeout: return "IO 超时";
    case GwCanUnavailable: return "CAN 不可用";
    case GwIoUnavailable: return "IO 不可用";
    default: return "未知错误";
    }
}

QString showTypeIdToString(ShowTypeId id)
{
    switch (id) {
    case ShowTypeId::AudioVideo: return QStringLiteral("av");
    case ShowTypeId::Power:      return QStringLiteral("power");
    case ShowTypeId::Light:      return QStringLiteral("light");
    case ShowTypeId::Sound:      return QStringLiteral("sound");
    case ShowTypeId::Laser:      return QStringLiteral("laser");
    case ShowTypeId::Mechanical: return QStringLiteral("mechanical");
    case ShowTypeId::Water:      return QStringLiteral("water");
    case ShowTypeId::LedScreen:  return QStringLiteral("led");
    case ShowTypeId::Custom:     return QStringLiteral("custom");
    }
    return QStringLiteral("custom");
}

ShowTypeId showTypeIdFromString(const QString &text, bool *ok)
{
    const QString t = text.trimmed().toLower();
    if (t == QStringLiteral("av") || t == QStringLiteral("audio") || t == QStringLiteral("audiovideo")) {
        if (ok) *ok = true;
        return ShowTypeId::AudioVideo;
    }
    if (t == QStringLiteral("power")) { if (ok) *ok = true; return ShowTypeId::Power; }
    if (t == QStringLiteral("light") || t == QStringLiteral("lighting")) { if (ok) *ok = true; return ShowTypeId::Light; }
    if (t == QStringLiteral("sound") || t == QStringLiteral("audio")) { if (ok) *ok = true; return ShowTypeId::Sound; }
    if (t == QStringLiteral("laser")) { if (ok) *ok = true; return ShowTypeId::Laser; }
    if (t == QStringLiteral("mechanical") || t == QStringLiteral("mech")) { if (ok) *ok = true; return ShowTypeId::Mechanical; }
    if (t == QStringLiteral("water")) { if (ok) *ok = true; return ShowTypeId::Water; }
    if (t == QStringLiteral("led") || t == QStringLiteral("ledscreen")) { if (ok) *ok = true; return ShowTypeId::LedScreen; }
    if (ok) *ok = false;
    return ShowTypeId::Custom;
}

QString showTypeDisplayName(ShowTypeId id)
{
    switch (id) {
    case ShowTypeId::AudioVideo: return QStringLiteral("音视频播放");
    case ShowTypeId::Power:      return QStringLiteral("电源控制");
    case ShowTypeId::Light:      return QStringLiteral("灯光控制");
    case ShowTypeId::Sound:      return QStringLiteral("音响控制");
    case ShowTypeId::Laser:      return QStringLiteral("激光控制");
    case ShowTypeId::Mechanical: return QStringLiteral("机械控制");
    case ShowTypeId::Water:      return QStringLiteral("水火特效控制");
    case ShowTypeId::LedScreen:  return QStringLiteral("LED 屏控制");
    case ShowTypeId::Custom:     return QStringLiteral("自定义");
    }
    return QStringLiteral("自定义");
}

QString showTypeCategory(ShowTypeId id)
{
    switch (id) {
    case ShowTypeId::AudioVideo: return QStringLiteral("音视频");
    case ShowTypeId::Power:      return QStringLiteral("电源");
    case ShowTypeId::Light:      return QStringLiteral("灯光");
    case ShowTypeId::Sound:      return QStringLiteral("音视频");
    case ShowTypeId::Laser:      return QStringLiteral("动效");
    case ShowTypeId::Mechanical: return QStringLiteral("动效");
    case ShowTypeId::Water:      return QStringLiteral("动效");
    case ShowTypeId::LedScreen:  return QStringLiteral("灯光");
    case ShowTypeId::Custom:     return QStringLiteral("其它");
    }
    return QStringLiteral("其它");
}

QColor defaultColorFor(ShowTypeId id)
{
    switch (id) {
    case ShowTypeId::AudioVideo: return QColor("#4A90E2");
    case ShowTypeId::Power:      return QColor("#E24A4A");
    case ShowTypeId::Light:      return QColor("#F5A623");
    case ShowTypeId::Sound:      return QColor("#7B68EE");
    case ShowTypeId::Laser:      return QColor("#FF4081");
    case ShowTypeId::Mechanical: return QColor("#607D8B");
    case ShowTypeId::Water:      return QColor("#26C6DA");
    case ShowTypeId::LedScreen:  return QColor("#3DCB8A");
    case ShowTypeId::Custom:     return QColor("#9E9E9E");
    }
    return QColor("#9E9E9E");
}

QStringList builtinTypeIds()
{
    return { QStringLiteral("av"), QStringLiteral("power"), QStringLiteral("light"),
             QStringLiteral("sound"), QStringLiteral("laser"), QStringLiteral("mechanical"),
             QStringLiteral("water"), QStringLiteral("led") };
}

QString clockStateToString(ClockState state)
{
    switch (state) {
    case ClockState::Stopped: return QStringLiteral("Stopped");
    case ClockState::Running: return QStringLiteral("Running");
    case ClockState::Paused:  return QStringLiteral("Paused");
    }
    return QStringLiteral("Stopped");
}

IoKind ioKindFromString(const QString &text, bool *ok)
{
    const QString t = text.trimmed().toUpper();
    if (t == QStringLiteral("DI")) { if (ok) *ok = true; return IoKind::DI; }
    if (t == QStringLiteral("DO")) { if (ok) *ok = true; return IoKind::DO; }
    if (t == QStringLiteral("AI")) { if (ok) *ok = true; return IoKind::AI; }
    if (t == QStringLiteral("AO")) { if (ok) *ok = true; return IoKind::AO; }
    if (ok) *ok = false;
    return IoKind::DI;
}

QString ioKindToString(IoKind kind)
{
    switch (kind) {
    case IoKind::DI: return QStringLiteral("DI");
    case IoKind::DO: return QStringLiteral("DO");
    case IoKind::AI: return QStringLiteral("AI");
    case IoKind::AO: return QStringLiteral("AO");
    }
    return QStringLiteral("DI");
}

IoDataType ioDataTypeFromString(const QString &text, bool *ok)
{
    const QString t = text.trimmed().toLower();
    if (t == QStringLiteral("bit")) { if (ok) *ok = true; return IoDataType::Bit; }
    if (t == QStringLiteral("u16"))  { if (ok) *ok = true; return IoDataType::U16; }
    if (t == QStringLiteral("i16"))  { if (ok) *ok = true; return IoDataType::I16; }
    if (t == QStringLiteral("u32"))  { if (ok) *ok = true; return IoDataType::U32; }
    if (t == QStringLiteral("i32"))  { if (ok) *ok = true; return IoDataType::I32; }
    if (t == QStringLiteral("f32"))  { if (ok) *ok = true; return IoDataType::F32; }
    if (t == QStringLiteral("f64"))  { if (ok) *ok = true; return IoDataType::F64; }
    if (ok) *ok = false;
    return IoDataType::U16;
}

QString ioDataTypeToString(IoDataType type)
{
    switch (type) {
    case IoDataType::Bit: return QStringLiteral("bit");
    case IoDataType::U16: return QStringLiteral("u16");
    case IoDataType::I16: return QStringLiteral("i16");
    case IoDataType::U32: return QStringLiteral("u32");
    case IoDataType::I32: return QStringLiteral("i32");
    case IoDataType::F32: return QStringLiteral("f32");
    case IoDataType::F64: return QStringLiteral("f64");
    }
    return QStringLiteral("u16");
}

IoWordOrder ioWordOrderFromString(const QString &text, bool *ok)
{
    const QString t = text.trimmed().toUpper();
    if (t == QStringLiteral("ABCD")) { if (ok) *ok = true; return IoWordOrder::Abcd; }
    if (t == QStringLiteral("CDAB")) { if (ok) *ok = true; return IoWordOrder::Cdab; }
    if (t == QStringLiteral("BADC")) { if (ok) *ok = true; return IoWordOrder::Badc; }
    if (t == QStringLiteral("DCBA")) { if (ok) *ok = true; return IoWordOrder::Dcba; }
    if (ok) *ok = false;
    return IoWordOrder::Abcd;
}

QString ioWordOrderToString(IoWordOrder order)
{
    switch (order) {
    case IoWordOrder::Abcd: return QStringLiteral("ABCD");
    case IoWordOrder::Cdab: return QStringLiteral("CDAB");
    case IoWordOrder::Badc: return QStringLiteral("BADC");
    case IoWordOrder::Dcba: return QStringLiteral("DCBA");
    }
    return QStringLiteral("ABCD");
}

PointAction pointActionFromString(const QString &text, bool *ok)
{
    const QString t = text.trimmed().toLower();
    if (t == QStringLiteral("read"))  { if (ok) *ok = true; return PointAction::Read; }
    if (t == QStringLiteral("pulse")) { if (ok) *ok = true; return PointAction::Pulse; }
    if (t == QStringLiteral("write")) { if (ok) *ok = true; return PointAction::Write; }
    if (ok) *ok = false;
    return PointAction::Write;
}

QString pointActionToString(PointAction action)
{
    switch (action) {
    case PointAction::Read:  return QStringLiteral("Read");
    case PointAction::Write: return QStringLiteral("Write");
    case PointAction::Pulse: return QStringLiteral("Pulse");
    }
    return QStringLiteral("Write");
}

QJsonObject EventPayload::toJson() const
{
    QJsonObject obj;
    if (!method.isEmpty()) obj.insert(QStringLiteral("method"), method);
    if (methodSlot > 0) obj.insert(QStringLiteral("methodSlot"), methodSlot);
    if (!params.isEmpty()) obj.insert(QStringLiteral("params"), QJsonObject::fromVariantMap(params));
    obj.insert(QStringLiteral("targetPoint"), targetPoint);
    obj.insert(QStringLiteral("action"), pointActionToString(action));
    if (!value.isNull()) obj.insert(QStringLiteral("value"), QJsonValue::fromVariant(value));
    if (!raw.isNull()) obj.insert(QStringLiteral("raw"), QJsonValue::fromVariant(raw));
    if (delayMs) obj.insert(QStringLiteral("delayMs"), delayMs);
    if (!attributes.isEmpty()) obj.insert(QStringLiteral("attributes"), QJsonObject::fromVariantMap(attributes));
    if (!sequence.isEmpty()) obj.insert(QStringLiteral("sequence"), QJsonArray::fromVariantList(sequence));
    return obj;
}

EventPayload EventPayload::fromJson(const QJsonObject &obj)
{
    EventPayload p;
    p.attributes = obj.value(QStringLiteral("attributes")).toObject().toVariantMap();
    p.method = obj.value(QStringLiteral("method")).toString(p.attributes.value(QStringLiteral("method")).toString());
    p.methodSlot = obj.value(QStringLiteral("methodSlot"))
                      .toInt(p.attributes.value(QStringLiteral("methodSlot")).toInt(0));
    p.params = obj.value(QStringLiteral("params")).toObject().toVariantMap();
    if (p.params.isEmpty())
        p.params = p.attributes.value(QStringLiteral("params")).toMap();
    p.targetPoint = obj.value(QStringLiteral("targetPoint")).toString();
    bool ok = false;
    p.action = pointActionFromString(obj.value(QStringLiteral("action")).toString(QStringLiteral("Write")), &ok);
    if (!ok) p.action = PointAction::Write;
    p.value = obj.value(QStringLiteral("value")).toVariant();
    p.raw = obj.value(QStringLiteral("raw")).toVariant();
    p.delayMs = obj.value(QStringLiteral("delayMs")).toInt(0);
    if (obj.contains(QStringLiteral("sequence")))
        p.sequence = obj.value(QStringLiteral("sequence")).toArray().toVariantList();
    return p;
}

QString colorToString(const QColor &color, const QColor &fallback)
{
    const QColor c = color.isValid() ? color : fallback;
    return c.name(QColor::HexRgb);
}

QColor colorFromString(const QString &text, const QColor &fallback)
{
    const QColor c(text.trimmed());
    return c.isValid() ? c : fallback;
}

bool isValidTimeMs(qint64 ms, qint64 durationMs)
{
    return ms >= 0 && (durationMs <= 0 || ms < durationMs);
}

QString formatTimeMs(qint64 ms)
{
    if (ms < 0) return QStringLiteral("--:--:--.---");
    const qint64 h = ms / 3600000;
    const qint64 m = (ms % 3600000) / 60000;
    const qint64 s = (ms % 60000) / 1000;
    const qint64 z = ms % 1000;
    return QString::asprintf("%02lld:%02lld:%02lld.%03lld",
                             static_cast<long long>(h), static_cast<long long>(m),
                             static_cast<long long>(s), static_cast<long long>(z));
}

} // namespace ls
