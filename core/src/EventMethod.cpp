#include "lightshow/EventMethod.h"

#include <QRegularExpression>

#include <algorithm>
#include <initializer_list>

namespace ls {

QString protocolMethodName(const QString &protocol)
{
    // 程序配置里写协议名，内部落到方法名。
    if (protocol.compare(QStringLiteral("ArtNet"), Qt::CaseInsensitive) == 0
        || protocol == QStringLiteral("artnetDmx"))
        return QStringLiteral("artnetDmx");
    if (protocol.compare(QStringLiteral("通用"), Qt::CaseInsensitive) == 0
        || protocol.compare(QStringLiteral("通用十六进制"), Qt::CaseInsensitive) == 0
        || protocol == QStringLiteral("rawHex"))
        return QStringLiteral("rawHex");
    return QStringLiteral("writeMultipleRegisters");   // 默认：Modbus（写多个寄存器）
}

int eventMethodBaseAddress(const QString &typeId, bool *ok)
{
    const QStringList ids = eventMethodTypeIds();
    for (int i = 0; i < ids.size(); ++i) {
        if (ids.at(i) == typeId) {
            if (ok) *ok = true;
            return 1 + i * kEventMethodAddressStride;
        }
    }
    if (ok) *ok = false;
    return 0;
}

int eventMethodAddress(const QString &typeId, int slot, bool *ok)
{
    if (slot < 1 || slot > kEventMethodSlots) {
        if (ok) *ok = false;
        return 0;
    }
    const int base = eventMethodBaseAddress(typeId, ok);
    if (base == 0)
        return 0;
    return base + slot - 1;
}

QString methodSlotPointName(const QString &typeId, int slot)
{
    return QStringLiteral("%1.method.slot%2").arg(typeId).arg(slot);
}

QStringList eventMethodTypeIds()
{
    QStringList ids = builtinTypeIds();
    ids.append(QStringLiteral("custom"));
    return ids;
}

namespace {

QString g_methodType;
QHash<QString, int> g_methodSlots;

void beginMethodType(const QString &typeId)
{
    g_methodType = typeId;
    g_methodSlots[typeId] = 1;
}

int nextMethodSlot()
{
    if (g_methodType.isEmpty())
        return 0;
    int &slot = g_methodSlots[g_methodType];
    if (slot < 1)
        slot = 1;
    const int result = slot++;
    return result <= kEventMethodSlots ? result : 0;
}

PointBinding bind(const QString &pointName, PointAction action, const QString &valueExpr,
                  BindingValueType valueType = BindingValueType::Numeric,
                  const QString &addressExpr = QString(), bool blockWrite = false)
{
    PointBinding b;
    b.pointName = pointName;
    b.action = action;
    b.valueExpr = valueExpr;
    b.valueType = valueType;
    b.addressExpr = addressExpr;
    b.blockWrite = blockWrite;
    return b;
}

PointBinding methodTriggerBinding(const QString &typeId, int slot)
{
    return bind(methodSlotPointName(typeId, slot), PointAction::Pulse, QStringLiteral("1"));
}

EventMethodSpec makeMethod(const QString &method, const QString &displayName,
                           const QVariantMap &params, std::initializer_list<PointBinding> bindings)
{
    EventMethodSpec spec;
    spec.typeId = g_methodType;
    spec.method = method;
    spec.displayName = displayName;
    spec.slot = nextMethodSlot();
    spec.params = params;
    for (const PointBinding &b : bindings)
        spec.bindings.append(b);
    return spec;
}

QVariantMap paramDef(const QString &type, bool required,
                     const QVariant &min = QVariant(), const QVariant &max = QVariant(),
                     const QVariant &defaultValue = QVariant(), const QString &unit = QString())
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), type);
    def.insert(QStringLiteral("required"), required);
    if (min.isValid()) def.insert(QStringLiteral("min"), min);
    if (max.isValid()) def.insert(QStringLiteral("max"), max);
    if (defaultValue.isValid()) def.insert(QStringLiteral("default"), defaultValue);
    if (!unit.isEmpty()) def.insert(QStringLiteral("unit"), unit);
    return def;
}

QVariantMap pString(bool required = true)
{
    // 字符串参数默认空串：属性页给出一个可填的空位，不留未定义。
    return paramDef(QStringLiteral("string"), required, QVariant(), QVariant(), QString());
}

QVariantMap pBool(bool required = true, bool defaultValue = false)
{
    return paramDef(QStringLiteral("bool"), required, QVariant(), QVariant(), defaultValue);
}

QVariantMap pInt(int min, int max, bool required = true, const QVariant &defaultValue = QVariant())
{
    QVariantMap def = paramDef(QStringLiteral("int"), required, min, max, defaultValue);
    // 没有显式默认值时取最小值：属性页每个参数都有初始值。
    if (!defaultValue.isValid() && def.contains(QStringLiteral("min")))
        def.insert(QStringLiteral("default"), def.value(QStringLiteral("min")));
    return def;
}

/** 带中文显示名的数值参数（属性页按它显示标签）。 */
QVariantMap pIntNamed(int min, int max, const QString &label, bool required = true,
                     const QVariant &defaultValue = QVariant())
{
    QVariantMap def = pInt(min, max, required, defaultValue);
    def.insert(QStringLiteral("label"), label);
    return def;
}

QVariantMap pNumber(double min, double max, bool required = true,
                    const QVariant &defaultValue = QVariant(), const QString &unit = QString())
{
    return paramDef(QStringLiteral("number"), required, min, max, defaultValue, unit);
}

QString substituteToken(QString text, const QString &token, const QVariantMap &params,
                        const QStringList &keys)
{
    if (!text.contains(token))
        return text;
    for (const QString &key : keys) {
        if (params.contains(key))
            return text.replace(token, params.value(key).toString());
    }
    return text;
}

QString lengthPointNameFor(const QString &dataPoint)
{
    const QString suffix = QStringLiteral(".fileNameData");
    if (!dataPoint.endsWith(suffix))
        return QString();
    return dataPoint.chopped(suffix.size()) + QStringLiteral(".fileNameLen");
}

void applyParamDefaults(const EventMethodSpec &spec, QVariantMap &params)
{
    for (auto it = spec.params.constBegin(); it != spec.params.constEnd(); ++it) {
        const QVariantMap def = it.value().toMap();
        if (!params.contains(it.key()) && def.contains(QStringLiteral("default")))
            params.insert(it.key(), def.value(QStringLiteral("default")));
    }
}

QVariant evaluateNumericExpr(const QString &expr, const QVariantMap &params, bool *ok)
{
    const QString e = expr.trimmed();
    auto success = [ok](const QVariant &value) {
        if (ok) *ok = true;
        return value;
    };

    QRegularExpression re(QStringLiteral(R"(^strlen\(\s*params\.([A-Za-z_][A-Za-z0-9_]*)\s*\)\s*\+\s*1$)"));
    QRegularExpressionMatch match = re.match(e);
    if (match.hasMatch())
        return success(params.value(match.captured(1)).toString().toUtf8().size() + 1);

    re.setPattern(QStringLiteral(R"(^params\.([A-Za-z_][A-Za-z0-9_]*)\s*\?\s*1\s*:\s*0$)"));
    match = re.match(e);
    if (match.hasMatch())
        return success(params.value(match.captured(1)).toBool() ? 1 : 0);

    re.setPattern(QStringLiteral(R"(^!params\.([A-Za-z_][A-Za-z0-9_]*)$)"));
    match = re.match(e);
    if (match.hasMatch())
        return success(params.value(match.captured(1)).toBool() ? 0 : 1);

    re.setPattern(QStringLiteral(R"(^params\.([A-Za-z_][A-Za-z0-9_]*)$)"));
    match = re.match(e);
    if (match.hasMatch())
        return success(params.value(match.captured(1)));

    if (e == QStringLiteral("1") || e == QStringLiteral("0"))
        return success(e.toInt());

    bool converted = false;
    const double number = e.toDouble(&converted);
    if (converted)
        return success(number);

    if (ok) *ok = false;
    return QVariant();
}

QString evaluateStringExpr(const QString &expr, const QVariantMap &params, bool *ok)
{
    const QString e = expr.trimmed();
    const QRegularExpression re(QStringLiteral(R"(^params\.([A-Za-z_][A-Za-z0-9_]*)$)"));
    const QRegularExpressionMatch match = re.match(e);
    if (match.hasMatch()) {
        if (ok) *ok = true;
        return params.value(match.captured(1)).toString();
    }
    if ((e.startsWith(QLatin1Char('"')) && e.endsWith(QLatin1Char('"')))
        || (e.startsWith(QLatin1Char('\'')) && e.endsWith(QLatin1Char('\'')))) {
        if (ok) *ok = true;
        return e.mid(1, qMax(0, e.size() - 2));
    }
    if (ok) *ok = false;
    return QString();
}

/** ArtNet 序列号：每发一帧递增，接收端据此判断新旧。 */
quint8 nextArtNetSequence()
{
    static quint8 sequence = 0;
    const quint8 current = sequence;
    sequence = static_cast<quint8>((sequence + 1) & 0xFF);
    return current;
}

/** 解析十六进制字节串（允许空格与 0x 前缀）。 */
QByteArray parseHexBytes(const QString &text)
{
    QString cleaned = text.trimmed();
    cleaned.remove(QLatin1Char(' '));
    cleaned.remove(QLatin1Char(','));
    cleaned.remove(QLatin1Char('\t'));
    if (cleaned.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive))
        cleaned = cleaned.mid(2);
    if (cleaned.isEmpty() || cleaned.size() % 2 != 0)
        return QByteArray();
    QByteArray bytes;
    for (int i = 0; i < cleaned.size(); i += 2) {
        bool ok = false;
        const int value = cleaned.mid(i, 2).toInt(&ok, 16);
        if (!ok)
            return QByteArray();
        bytes.append(static_cast<char>(value));
    }
    return bytes;
}

/**
 * 通用方法：与事件类型无关，任何事件都能用。
 * - artnetDmx：按 ArtNet 3 的 ArtDMX 报文组织，数据段留空由外部输入；
 * - rawHex：事件内容就是填入的若干十六进制字节（数据数量与内容都由事件卡片填）。
 */
void registerCommonMethodsFor(EventMethodRegistry &registry, const QString &typeId)
{
    {
        // ArtNet 只需三个输入：域、通道、值；其余按 ArtNet 标准自动组织。
        QVariantMap p;
        p.insert(QStringLiteral("domain"), pIntNamed(0, 255, QStringLiteral("域"), false, 0));
        p.insert(QStringLiteral("channel"), pIntNamed(0, 511, QStringLiteral("通道"), false, 0));
        p.insert(QStringLiteral("value"), pIntNamed(0, 255, QStringLiteral("值"), false, 0));
        EventMethodSpec spec;
        spec.typeId = typeId;
        spec.method = QStringLiteral("artnetDmx");
        spec.displayName = QStringLiteral("ArtNet DMX 报文");
        // ArtNet 用扩展槽位（21 起）。
        spec.slot = kFixedEventMethodSlots + 1;
        spec.params = p;
        spec.frameKind = EventFrameKind::ArtNetDmx;
        registry.registerMethod(typeId, spec);
    }
    {
        // Modbus「写多个寄存器」(FC16)：所有类型都要能用 Modbus 协议。
        // 插件类型自带同名方法（字段与取值约束更全），不覆盖。
        if (!registry.contains(typeId, QStringLiteral("writeMultipleRegisters"))) {
            QVariantMap p;
            p.insert(QStringLiteral("slave"), pIntNamed(0, 247, QStringLiteral("从机地址"), false, QVariant()));
            p.insert(QStringLiteral("function"), pIntNamed(0, 255, QStringLiteral("功能码"), false, 16));
            p.insert(QStringLiteral("address"), pIntNamed(0, 65535, QStringLiteral("起始地址"), false, 1));
            p.insert(QStringLiteral("value"), pIntNamed(0, 65535, QStringLiteral("寄存器数据"), false, 0));
            EventMethodSpec spec;
            spec.typeId = typeId;
            spec.method = QStringLiteral("writeMultipleRegisters");
            spec.displayName = QStringLiteral("写多个寄存器");
            spec.withoutTriggerPoint = true;
            spec.params = p;
            PointBinding binding;
            binding.pointName = QStringLiteral("av.cmd.a01");
            binding.action = PointAction::Write;
            binding.valueExpr = QStringLiteral("params.value");
            binding.addressExpr = QStringLiteral("params.address");
            binding.slaveExpr = QStringLiteral("params.slave");
            binding.functionCodeExpr = QStringLiteral("params.function");
            binding.blockWrite = true;
            spec.bindings.append(binding);
            registry.registerMethod(typeId, spec);
        }
    }
    {
        QVariantMap p;
        // 数据数量与数据内容都留空：由事件卡片（属性页）填写。
        p.insert(QStringLiteral("byteCount"), pInt(0, 1500, false, QVariant()));
        p.insert(QStringLiteral("payload"), pString(false));
        EventMethodSpec spec;
        spec.typeId = typeId;
        spec.method = QStringLiteral("rawHex");
        spec.displayName = QStringLiteral("通用十六进制报文");
        // 通用方法用固定槽位：slot 留空由注册表自动分配到前 20 个里的空位。
        spec.slot = 0;
        spec.params = p;
        spec.frameKind = EventFrameKind::RawHex;
        registry.registerMethod(typeId, spec);
    }
}

void registerAvMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("av"));
    {
        QVariantMap p;
        p.insert(QStringLiteral("fileName"), pString());
        p.insert(QStringLiteral("loop"), pBool(false, false));
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("play"), QStringLiteral("播放"), p, {
                bind(QStringLiteral("av.player.fileNameData"), PointAction::Write,
                     QStringLiteral("params.fileName"), BindingValueType::String),
                bind(QStringLiteral("av.player.fileNameLen"), PointAction::Write,
                     QStringLiteral("strlen(params.fileName)+1")),
                bind(QStringLiteral("av.player.play"), PointAction::Pulse, QStringLiteral("1"))
            }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("fileName"), pString());
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("loadMedia"), QStringLiteral("加载媒体"), p, {
                bind(QStringLiteral("av.player.fileNameData"), PointAction::Write,
                     QStringLiteral("params.fileName"), BindingValueType::String),
                bind(QStringLiteral("av.player.fileNameLen"), PointAction::Write,
                     QStringLiteral("strlen(params.fileName)+1"))
            }));
    }
    registry.registerMethod(QStringLiteral("av"),
        makeMethod(QStringLiteral("stop"), QStringLiteral("停止"), QVariantMap(), {
            bind(QStringLiteral("av.player.stop"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("av"),
        makeMethod(QStringLiteral("pause"), QStringLiteral("暂停"), QVariantMap(), {
            bind(QStringLiteral("av.player.pause"), PointAction::Pulse, QStringLiteral("1")) }));
    {
        QVariantMap p;
        p.insert(QStringLiteral("ms"), pInt(0, 86400000));
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("seek"), QStringLiteral("定位"), p, {
                bind(QStringLiteral("av.player.seekMs"), PointAction::Write, QStringLiteral("params.ms")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("setVolume"), QStringLiteral("音量"), p, {
                bind(QStringLiteral("av.player.volume"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("setMute"), QStringLiteral("静音"), p, {
                bind(QStringLiteral("av.player.mute"), PointAction::Write,
                     QStringLiteral("params.on ? 1 : 0")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("av"),
            makeMethod(QStringLiteral("setLoop"), QStringLiteral("循环"), p, {
                bind(QStringLiteral("av.player.loop"), PointAction::Write,
                     QStringLiteral("params.on ? 1 : 0")) }));
    }
}

void registerPowerMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("power"));
    QVariantMap channel;
    channel.insert(QStringLiteral("channel"), pInt(1, 32));
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("on"), QStringLiteral("打开"), channel, {
            bind(QStringLiteral("power.ch{N}.on"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("off"), QStringLiteral("关闭"), channel, {
            bind(QStringLiteral("power.ch{N}.off"), PointAction::Pulse, QStringLiteral("1")) }));
    // 状态回读未接入前，toggle 退化为向 on 点写 1（与 docs/04 第 7 章降级说明一致）。
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("toggle"), QStringLiteral("翻转"), channel, {
            bind(QStringLiteral("power.ch{N}.on"), PointAction::Write, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("onAll"), QStringLiteral("全开"), QVariantMap(), {
            bind(QStringLiteral("power.all.on"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("offAll"), QStringLiteral("全关"), QVariantMap(), {
            bind(QStringLiteral("power.all.off"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("power"),
        makeMethod(QStringLiteral("query"), QStringLiteral("查询"), channel, {
            bind(QStringLiteral("power.ch{N}.state"), PointAction::Read, QString()) }));
}

void registerLightMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("light"));
    {
        QVariantMap p;
        p.insert(QStringLiteral("sceneId"), pInt(1, 65535));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("scene"), QStringLiteral("选择场景"), p, {
                bind(QStringLiteral("light.scene.id"), PointAction::Write, QStringLiteral("params.sceneId")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("sceneId"), pInt(1, 65535));
        p.insert(QStringLiteral("cueId"), pInt(1, 65535));
        p.insert(QStringLiteral("fileName"), pString());
        p.insert(QStringLiteral("fps"), pInt(1, 240));
        p.insert(QStringLiteral("loop"), pBool(false, false));
        p.insert(QStringLiteral("startMs"), pInt(0, 86400000, false, 0));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("cuePlay"), QStringLiteral("播放片段"), p, {
                bind(QStringLiteral("light.scene.id"), PointAction::Write, QStringLiteral("params.sceneId")),
                bind(QStringLiteral("light.cue.id"), PointAction::Write, QStringLiteral("params.cueId")),
                bind(QStringLiteral("light.cue.fileNameData"), PointAction::Write,
                     QStringLiteral("params.fileName"), BindingValueType::String),
                bind(QStringLiteral("light.cue.fileNameLen"), PointAction::Write,
                     QStringLiteral("strlen(params.fileName)+1")),
                bind(QStringLiteral("light.cue.fps"), PointAction::Write, QStringLiteral("params.fps")),
                bind(QStringLiteral("light.cue.startMs"), PointAction::Write, QStringLiteral("params.startMs")),
                bind(QStringLiteral("light.cue.loop"), PointAction::Write,
                     QStringLiteral("params.loop ? 1:0")),
                bind(QStringLiteral("light.cue.play"), PointAction::Pulse, QStringLiteral("1"))
            }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("sceneId"), pInt(1, 65535));
        p.insert(QStringLiteral("cueId"), pInt(1, 65535));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("cueStop"), QStringLiteral("停止片段"), p, {
                bind(QStringLiteral("light.cue.stop"), PointAction::Pulse, QStringLiteral("1")) }));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("cuePause"), QStringLiteral("暂停片段"), p, {
                bind(QStringLiteral("light.cue.pause"), PointAction::Pulse, QStringLiteral("1")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 512));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("dimmer"), QStringLiteral("调光"), p, {
                bind(QStringLiteral("light.dimmer.{N}"), PointAction::Write, QStringLiteral("params.value")) }));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("query"), QStringLiteral("查询亮度"), p, {
                bind(QStringLiteral("light.dimmer.{N}"), PointAction::Read, QString()) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 512));
        p.insert(QStringLiteral("r"), pInt(0, 255));
        p.insert(QStringLiteral("g"), pInt(0, 255));
        p.insert(QStringLiteral("b"), pInt(0, 255));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("color"), QStringLiteral("颜色"), p, {
                bind(QStringLiteral("light.color.{N}.r"), PointAction::Write, QStringLiteral("params.r")),
                bind(QStringLiteral("light.color.{N}.g"), PointAction::Write, QStringLiteral("params.g")),
                bind(QStringLiteral("light.color.{N}.b"), PointAction::Write, QStringLiteral("params.b"))
            }));
    }
    registry.registerMethod(QStringLiteral("light"),
        makeMethod(QStringLiteral("blackout"), QStringLiteral("全灭"), QVariantMap(), {
            bind(QStringLiteral("light.blackout"), PointAction::Pulse, QStringLiteral("1")) }));
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 512));
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("strobe"), QStringLiteral("频闪"), p, {
                bind(QStringLiteral("light.strobe.{N}"), PointAction::Write,
                     QStringLiteral("params.on ? 1 : 0")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 512));
        p.insert(QStringLiteral("target"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        p.insert(QStringLiteral("ms"), pInt(0, 3600000));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("fade"), QStringLiteral("渐变"), p, {
                bind(QStringLiteral("light.fade.{N}.target"), PointAction::Write, QStringLiteral("params.target")),
                bind(QStringLiteral("light.fade.{N}.ms"), PointAction::Write, QStringLiteral("params.ms"))
            }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("fps"), pInt(1, 240));
        registry.registerMethod(QStringLiteral("light"),
            makeMethod(QStringLiteral("setCueFps"), QStringLiteral("设置片段帧率"), p, {
                bind(QStringLiteral("light.cue.fps"), PointAction::Write, QStringLiteral("params.fps")) }));
    }
}

void registerSoundMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("sound"));
    {
        QVariantMap p;
        p.insert(QStringLiteral("input"), pInt(1, 16));
        p.insert(QStringLiteral("output"), pInt(1, 16));
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("matrixRoute"), QStringLiteral("矩阵路由"), p, {
                bind(QStringLiteral("sound.matrix.in{I}.out{O}.route"), PointAction::Write,
                     QStringLiteral("params.on ? 1:0")) }));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("matrixGain"), QStringLiteral("交叉点增益"), p, {
                bind(QStringLiteral("sound.matrix.in{I}.out{O}.gain"), PointAction::Write,
                     QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("input"), pInt(1, 16));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("inputGain"), QStringLiteral("输入增益"), p, {
                bind(QStringLiteral("sound.input.{N}.gain"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("output"), pInt(1, 16));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("outputGain"), QStringLiteral("输出增益"), p, {
                bind(QStringLiteral("sound.output.{N}.gain"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("zone"), pInt(1, 16));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("zoneVolume"), QStringLiteral("分区音量"), p, {
                bind(QStringLiteral("sound.zone{N}.volume"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("zone"), pInt(1, 16));
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("zoneMute"), QStringLiteral("分区静音"), p, {
                bind(QStringLiteral("sound.zone{N}.mute"), PointAction::Write,
                     QStringLiteral("params.on ? 1:0")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("fileName"), pString());
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("loadConfig"), QStringLiteral("调用配置文件"), p, {
                bind(QStringLiteral("sound.dsp.fileNameData"), PointAction::Write,
                     QStringLiteral("params.fileName"), BindingValueType::String),
                bind(QStringLiteral("sound.dsp.fileNameLen"), PointAction::Write,
                     QStringLiteral("strlen(params.fileName)+1")),
                bind(QStringLiteral("sound.dsp.load"), PointAction::Pulse, QStringLiteral("1"))
            }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("preset"), pInt(1, 65535));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("eqPreset"), QStringLiteral("EQ 预设"), p, {
                bind(QStringLiteral("sound.eq.preset"), PointAction::Write, QStringLiteral("params.preset")) }));
    }
    registry.registerMethod(QStringLiteral("sound"),
        makeMethod(QStringLiteral("play"), QStringLiteral("播放"), QVariantMap(), {
            bind(QStringLiteral("sound.player.play"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("sound"),
        makeMethod(QStringLiteral("stop"), QStringLiteral("停止"), QVariantMap(), {
            bind(QStringLiteral("sound.player.stop"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("sound"),
        makeMethod(QStringLiteral("pause"), QStringLiteral("暂停"), QVariantMap(), {
            bind(QStringLiteral("sound.player.pause"), PointAction::Pulse, QStringLiteral("1")) }));
    {
        QVariantMap p;
        p.insert(QStringLiteral("ms"), pInt(0, 86400000));
        registry.registerMethod(QStringLiteral("sound"),
            makeMethod(QStringLiteral("seek"), QStringLiteral("定位"), p, {
                bind(QStringLiteral("sound.player.seekMs"), PointAction::Write, QStringLiteral("params.ms")) }));
    }
}

void registerLaserMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("laser"));
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 16));
        p.insert(QStringLiteral("on"), pBool());
        registry.registerMethod(QStringLiteral("laser"),
            makeMethod(QStringLiteral("enable"), QStringLiteral("使能"), p, {
                bind(QStringLiteral("laser.ch{N}.enable"), PointAction::Write,
                     QStringLiteral("params.on ? 1 : 0")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("channel"), pInt(1, 16));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("laser"),
            makeMethod(QStringLiteral("setPower"), QStringLiteral("功率"), p, {
                bind(QStringLiteral("laser.ch{N}.power"), PointAction::Write, QStringLiteral("params.value")) }));
        registry.registerMethod(QStringLiteral("laser"),
            makeMethod(QStringLiteral("query"), QStringLiteral("查询功率"), p, {
                bind(QStringLiteral("laser.ch{N}.power"), PointAction::Read, QString()) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("patternId"), pInt(1, 65535));
        registry.registerMethod(QStringLiteral("laser"),
            makeMethod(QStringLiteral("pattern"), QStringLiteral("图案"), p, {
                bind(QStringLiteral("laser.pattern.id"), PointAction::Write, QStringLiteral("params.patternId")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("laser"),
            makeMethod(QStringLiteral("scanSpeed"), QStringLiteral("扫描速度"), p, {
                bind(QStringLiteral("laser.scan.speed"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    registry.registerMethod(QStringLiteral("laser"),
        makeMethod(QStringLiteral("interlock"), QStringLiteral("安全联锁"), QVariantMap(), {
            bind(QStringLiteral("laser.interlock"), PointAction::Read, QString()) }));
}

void registerMechanicalMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("mechanical"));
    // 本期只提供开关方法；定位/回零/速度/急停等待后续运动控制器网关扩展。
    QVariantMap p;
    p.insert(QStringLiteral("channel"), pInt(1, 32));
    registry.registerMethod(QStringLiteral("mechanical"),
        makeMethod(QStringLiteral("on"), QStringLiteral("打开"), p, {
            bind(QStringLiteral("mech.ch{N}.on"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("mechanical"),
        makeMethod(QStringLiteral("off"), QStringLiteral("关闭"), p, {
            bind(QStringLiteral("mech.ch{N}.off"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("mechanical"),
        makeMethod(QStringLiteral("toggle"), QStringLiteral("翻转"), p, {
            bind(QStringLiteral("mech.ch{N}.on"), PointAction::Write, QStringLiteral("1")) }));
}

void registerWaterMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("water"));
    // 本期只提供水泵/阀门开关；流量/压力/水型等待后续网关扩展。
    QVariantMap p;
    p.insert(QStringLiteral("channel"), pInt(1, 32));
    registry.registerMethod(QStringLiteral("water"),
        makeMethod(QStringLiteral("pumpOn"), QStringLiteral("水泵打开"), p, {
            bind(QStringLiteral("water.pump{N}.on"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("water"),
        makeMethod(QStringLiteral("pumpOff"), QStringLiteral("水泵关闭"), p, {
            bind(QStringLiteral("water.pump{N}.off"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("water"),
        makeMethod(QStringLiteral("valveOpen"), QStringLiteral("阀门打开"), p, {
            bind(QStringLiteral("water.valve{N}.open"), PointAction::Pulse, QStringLiteral("1")) }));
    registry.registerMethod(QStringLiteral("water"),
        makeMethod(QStringLiteral("valveClose"), QStringLiteral("阀门关闭"), p, {
            bind(QStringLiteral("water.valve{N}.close"), PointAction::Pulse, QStringLiteral("1")) }));
}

void registerLedMethods(EventMethodRegistry &registry)
{
    beginMethodType(QStringLiteral("led"));
    {
        QVariantMap p;
        p.insert(QStringLiteral("input"), pInt(1, 8));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("setInput"), QStringLiteral("切换输入通道"), p, {
                bind(QStringLiteral("led.processor.input"), PointAction::Write, QStringLiteral("params.input")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("mode"), pInt(1, 8));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("setMode"), QStringLiteral("切换屏模式"), p, {
                bind(QStringLiteral("led.processor.mode"), PointAction::Write, QStringLiteral("params.mode")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("screen"), pInt(1, 8));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("powerOn"), QStringLiteral("开关屏"), p, {
                bind(QStringLiteral("led.screen{N}.on"), PointAction::Pulse, QStringLiteral("1")) }));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("powerOff"), QStringLiteral("关屏"), p, {
                bind(QStringLiteral("led.screen{N}.off"), PointAction::Pulse, QStringLiteral("1")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("screen"), pInt(1, 8));
        p.insert(QStringLiteral("value"), pNumber(0, 100, true, QVariant(), QStringLiteral("%")));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("brightness"), QStringLiteral("亮度"), p, {
                bind(QStringLiteral("led.screen{N}.brightness"), PointAction::Write, QStringLiteral("params.value")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("screen"), pInt(1, 8));
        p.insert(QStringLiteral("programId"), pInt(1, 65535));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("program"), QStringLiteral("节目切换"), p, {
                bind(QStringLiteral("led.screen{N}.program"), PointAction::Write, QStringLiteral("params.programId")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("screen"), pInt(1, 8));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("play"), QStringLiteral("播放"), p, {
                bind(QStringLiteral("led.screen{N}.play"), PointAction::Pulse, QStringLiteral("1")) }));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("stop"), QStringLiteral("停止"), p, {
                bind(QStringLiteral("led.screen{N}.stop"), PointAction::Pulse, QStringLiteral("1")) }));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("pause"), QStringLiteral("暂停"), p, {
                bind(QStringLiteral("led.screen{N}.pause"), PointAction::Pulse, QStringLiteral("1")) }));
    }
    {
        QVariantMap p;
        p.insert(QStringLiteral("screen"), pInt(1, 8));
        p.insert(QStringLiteral("ms"), pInt(0, 86400000));
        registry.registerMethod(QStringLiteral("led"),
            makeMethod(QStringLiteral("seek"), QStringLiteral("定位"), p, {
                bind(QStringLiteral("led.screen{N}.seekMs"), PointAction::Write, QStringLiteral("params.ms")) }));
    }
}

void fillAllSlots(EventMethodRegistry &registry, const QString &typeId)
{
    for (int slot = 1; slot <= kEventMethodSlots; ++slot) {
        if (registry.findBySlot(typeId, slot).isValid())
            continue;
        EventMethodSpec reserved;
        reserved.typeId = typeId;
        reserved.slot = slot;
        reserved.reserved = true;
        if (slot <= kFixedEventMethodSlots) {
            reserved.method = QStringLiteral("fixed%1").arg(slot);
            reserved.displayName = QStringLiteral("固定预留 %1").arg(slot);
        } else {
            reserved.method = QStringLiteral("extended%1").arg(slot);
            reserved.displayName = QStringLiteral("扩展预留 %1").arg(slot);
        }
        registry.registerMethod(typeId, reserved);
    }
}

} // namespace

QString bindingValueTypeToString(BindingValueType type)
{
    return type == BindingValueType::String ? QStringLiteral("string") : QStringLiteral("numeric");
}

BindingValueType bindingValueTypeFromString(const QString &text, bool *ok)
{
    if (text.trimmed().compare(QStringLiteral("string"), Qt::CaseInsensitive) == 0) {
        if (ok) *ok = true;
        return BindingValueType::String;
    }
    if (text.trimmed().compare(QStringLiteral("numeric"), Qt::CaseInsensitive) == 0
        || text.trimmed().isEmpty()) {
        if (ok) *ok = true;
        return BindingValueType::Numeric;
    }
    if (ok) *ok = false;
    return BindingValueType::Numeric;
}

QString PointBinding::resolvePointName(const QVariantMap &params) const
{
    QString name = substituteToken(pointName, QStringLiteral("{N}"), params,
                                   { QStringLiteral("channel"), QStringLiteral("screen"),
                                     QStringLiteral("zone") });
    name = substituteToken(name, QStringLiteral("{I}"), params, { QStringLiteral("input") });
    name = substituteToken(name, QStringLiteral("{O}"), params, { QStringLiteral("output") });
    return name;
}

EventMethodRegistry &EventMethodRegistry::instance()
{
    static EventMethodRegistry registry;
    return registry;
}

void EventMethodRegistry::fillSlotsFor(const QString &typeId)
{
    // 插件提供的方法也走同一套槽位规则：未占用的槽位填固定/扩展预留。
    fillAllSlots(*this, typeId);
}

void EventMethodRegistry::registerMethod(const QString &typeId, const EventMethodSpec &spec)
{
    if (typeId.isEmpty() || spec.method.isEmpty())
        return;

    EventMethodSpec normalized = spec;
    normalized.typeId = typeId;
    QList<EventMethodSpec> &methods = m_methods[typeId];

    int slot = normalized.slot;
    if (slot < 1 || slot > kEventMethodSlots) {
        for (int candidate = 1; candidate <= kEventMethodSlots; ++candidate) {
            bool used = false;
            for (const EventMethodSpec &existing : methods) {
                if (existing.slot == candidate) { used = true; break; }
            }
            if (!used) { slot = candidate; break; }
        }
    }
    if (slot < 1 || slot > kEventMethodSlots)
        return;
    normalized.slot = slot;

    const QString triggerName = methodSlotPointName(typeId, slot);
    bool hasTrigger = false;
    for (const PointBinding &binding : normalized.bindings) {
        if (binding.pointName == triggerName) { hasTrigger = true; break; }
    }
    // 协议级方法（如直接写 Modbus 寄存器）本身就是触发动作，不再追加槽位触发点。
    if (!hasTrigger && !normalized.withoutTriggerPoint)
        normalized.bindings.append(methodTriggerBinding(typeId, slot));
    if (!normalized.isValid())
        return;

    for (EventMethodSpec &existing : methods) {
        if (existing.method == normalized.method || existing.slot == normalized.slot) {
            existing = normalized;
            return;
        }
    }
    methods.append(normalized);
}

bool EventMethodRegistry::contains(const QString &typeId, const QString &method) const
{
    const QList<EventMethodSpec> methods = m_methods.value(typeId);
    for (const EventMethodSpec &spec : methods) {
        if (spec.method == method)
            return true;
    }
    return false;
}

QStringList EventMethodRegistry::typesWithMethods() const
{
    return m_methods.keys();
}

QStringList EventMethodRegistry::methods(const QString &typeId) const
{
    QList<EventMethodSpec> sorted = m_methods.value(typeId);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const EventMethodSpec &a, const EventMethodSpec &b) { return a.slot < b.slot; });
    QStringList result;
    for (const EventMethodSpec &spec : sorted)
        result.append(spec.method);
    return result;
}

EventMethodSpec EventMethodRegistry::find(const QString &typeId, const QString &method) const
{
    for (const EventMethodSpec &spec : m_methods.value(typeId)) {
        if (spec.method == method)
            return spec;
    }
    return EventMethodSpec();
}

EventMethodSpec EventMethodRegistry::findBySlot(const QString &typeId, int slot) const
{
    for (const EventMethodSpec &spec : m_methods.value(typeId)) {
        if (spec.slot == slot)
            return spec;
    }
    return EventMethodSpec();
}

int EventMethodRegistry::slotOf(const QString &typeId, const QString &method) const
{
    return find(typeId, method).slot;
}

bool EventMethodRegistry::isReservedSlot(const QString &typeId, int slot) const
{
    return findBySlot(typeId, slot).reserved;
}

QVariantMap EventMethodRegistry::paramSchema(const QString &typeId, const QString &method) const
{
    return find(typeId, method).params;
}

ControlPointTable EventMethodRegistry::buildMethodPointTable(const QString &typeId) const
{
    ControlPointTable table;
    table.enabled = true;
    table.transport = QStringLiteral("control");
    table.slaveId = 1;
    appendMethodPoints(&table, typeId);
    return table;
}

QHash<QString, ControlPointTable> EventMethodRegistry::buildAllMethodPointTables() const
{
    QHash<QString, ControlPointTable> tables;
    for (const QString &typeId : eventMethodTypeIds())
        tables.insert(typeId, buildMethodPointTable(typeId));
    // 插件提供的类型同样有方法表（方法由宿主注册），点位表一并生成。
    for (const QString &typeId : typesWithMethods()) {
        if (!tables.contains(typeId))
            tables.insert(typeId, buildMethodPointTable(typeId));
    }
    return tables;
}

void EventMethodRegistry::appendMethodPoints(ControlPointTable *table, const QString &typeId) const
{
    if (!table)
        return;
    for (int slot = 1; slot <= kEventMethodSlots; ++slot) {
        const EventMethodSpec spec = findBySlot(typeId, slot);
        if (!spec.isValid())
            continue;
        const QString name = methodSlotPointName(typeId, slot);
        if (table->findPoint(name))
            continue;
        ControlPointSpec point;
        point.name = name;
        point.kind = IoKind::DO;
        point.address = eventMethodAddress(typeId, slot);
        point.writable = true;
        point.dataType = IoDataType::Bit;
        point.category = typeId;
        point.tags << QStringLiteral("method") << spec.method
                   << (spec.reserved ? QStringLiteral("reserved") : QStringLiteral("fixed"));
        table->points.append(point);
    }
}

int EventMethodRegistry::validateParams(const EventMethodSpec &spec, const QVariantMap &params) const
{
    for (auto it = spec.params.constBegin(); it != spec.params.constEnd(); ++it) {
        const QVariantMap def = it.value().toMap();
        const QString type = def.value(QStringLiteral("type")).toString();
        const bool required = def.value(QStringLiteral("required"), false).toBool();
        const QVariant value = params.value(it.key());

        if (!value.isValid() || (type == QStringLiteral("string") && value.toString().trimmed().isEmpty())) {
            if (required)
                return GwBadFrame;
            continue;
        }
        if (type == QStringLiteral("string"))
            continue;
        if (type == QStringLiteral("readonly"))
            continue;   // 只读展示位（如 MBAP 头的事务标识/长度），不参与执行
        if (type == QStringLiteral("choice"))
            continue;   // 枚举参数：值是选项里的实际值（数字或文本），不做数值校验
        if (type == QStringLiteral("bool")) {
            if (value.typeId() == QMetaType::Bool)
                continue;
            if (value.typeId() == QMetaType::QString) {
                const QString s = value.toString().trimmed().toLower();
                if (s == QStringLiteral("true") || s == QStringLiteral("false")
                    || s == QStringLiteral("1") || s == QStringLiteral("0"))
                    continue;
            }
            return GwBadFrame;
        }

        // 留空的数值参数视为未填（如从机地址留空 = 用网关配置的地址）。
        if (value.typeId() == QMetaType::QString && value.toString().trimmed().isEmpty()) {
            if (required)
                return GwBadFrame;
            continue;
        }
        bool ok = false;
        const double number = value.toDouble(&ok);
        if (!ok)
            return GwBadFrame;
        if (def.contains(QStringLiteral("min")) && number < def.value(QStringLiteral("min")).toDouble())
            return GwBadFrame;
        if (def.contains(QStringLiteral("max")) && number > def.value(QStringLiteral("max")).toDouble())
            return GwBadFrame;
    }
    return Ok;
}

void EventMethodRegistry::registerBuiltins()
{
    registerAvMethods(*this);
    registerPowerMethods(*this);
    registerLightMethods(*this);
    registerSoundMethods(*this);
    registerLaserMethods(*this);
    registerMechanicalMethods(*this);
    registerWaterMethods(*this);
    registerLedMethods(*this);

    for (const QString &typeId : eventMethodTypeIds()) {
        // 通用方法（ArtNet / 通用十六进制）：每种事件类型都能用。
        registerCommonMethodsFor(*this, typeId);
        fillAllSlots(*this, typeId);
    }
}

void EventMethodRegistry::registerCommonMethods(const QString &typeId)
{
    if (typeId.isEmpty())
        return;
    registerCommonMethodsFor(*this, typeId);
}

QVector<quint16> encodeModbusString(const QString &text, int registerCount,
                                    bool *ok, int *byteCount)
{
    QByteArray bytes = text.toUtf8();
    bytes.append('\0');
    const int capacity = qMax(0, registerCount) * 2;
    if (byteCount) *byteCount = bytes.size();
    if (bytes.isEmpty() || bytes.size() > capacity || registerCount <= 0) {
        if (ok) *ok = false;
        return QVector<quint16>();
    }

    QVector<quint16> registers(registerCount, 0);
    for (int i = 0; i < bytes.size(); i += 2) {
        const quint8 high = static_cast<quint8>(bytes.at(i));
        const quint8 low = (i + 1 < bytes.size()) ? static_cast<quint8>(bytes.at(i + 1)) : 0;
        registers[i / 2] = static_cast<quint16>((high << 8) | low);
    }
    registers.resize((bytes.size() + 1) / 2); // 只写实际使用寄存器；末尾低字节补零
    if (ok) *ok = true;
    return registers;
}

QString decodeModbusString(const QVector<quint16> &registers, int byteCount)
{
    QByteArray bytes;
    bytes.reserve(registers.size() * 2);
    for (quint16 reg : registers) {
        bytes.append(static_cast<char>(reg >> 8));
        bytes.append(static_cast<char>(reg & 0xFF));
    }
    if (byteCount >= 0)
        bytes.truncate(qMin(bytes.size(), byteCount));
    const int nul = bytes.indexOf('\0');
    if (nul >= 0)
        bytes.truncate(nul);
    return QString::fromUtf8(bytes);
}

EventMethodExecutor::EventMethodExecutor(IGateway *gateway, const ControlPointTable *table)
    : m_gateway(gateway)
    , m_table(table)
{
}

EventExecutionResult EventMethodExecutor::execute(const QString &typeId, const EventPayload &payload) const
{
    EventExecutionResult result;
    if (!m_gateway) { result.code = GwGatewayUnavailable; return result; }
    if (!m_table) { result.code = GwPointNotFound; return result; }

    const EventMethodRegistry &registry = EventMethodRegistry::instance();
    QString method = payload.method;
    QVariantMap params = payload.params;
    int methodSlot = payload.methodSlot;
    if (methodSlot <= 0)
        methodSlot = payload.attributes.value(QStringLiteral("methodSlot")).toInt(0);
    if (method.isEmpty()) {
        method = payload.attributes.value(QStringLiteral("method")).toString();
        if (params.isEmpty())
            params = payload.attributes.value(QStringLiteral("params")).toMap();
    }

    if (methodSlot > 0) {
        const EventMethodSpec spec = registry.findBySlot(typeId, methodSlot);
        if (!spec.isValid()) { result.code = GwCommandNotFound; return result; }
        method = spec.method;
        result.slot = methodSlot;
    } else {
        result.slot = registry.slotOf(typeId, method);
    }

    if (method.isEmpty()) {
        // 兼容旧版单指令事件：targetPoint/action/value/raw。
        if (payload.targetPoint.isEmpty()) { result.code = GwCommandNotFound; return result; }
        CommandRequest request;
        request.gatewayId = m_gateway->id();
        request.point = payload.targetPoint;
        request.action = payload.action;
        request.value = payload.value;
        request.raw = payload.raw;
        const CommandResult command = m_gateway->submit(request);
        result.commands.append(command);
        result.code = command.code;
        return result;
    }

    result.code = executeOne(typeId, method, params, result.commands, &result.slot);
    if (result.code != Ok)
        return result;

    for (const QVariant &entry : payload.sequence) {
        const QVariantMap item = entry.toMap();
        QString subMethod = item.value(QStringLiteral("method")).toString();
        const int subSlot = item.value(QStringLiteral("methodSlot")).toInt(0);
        if (subSlot > 0) {
            const EventMethodSpec spec = registry.findBySlot(typeId, subSlot);
            if (!spec.isValid()) { result.code = GwCommandNotFound; return result; }
            subMethod = spec.method;
        }
        if (!subMethod.isEmpty()) {
            int executedSlot = 0;
            result.code = executeOne(typeId, subMethod, item.value(QStringLiteral("params")).toMap(),
                                     result.commands, &executedSlot);
        } else if (!item.value(QStringLiteral("point")).toString().isEmpty()) {
            CommandRequest request;
            request.gatewayId = m_gateway->id();
            request.point = item.value(QStringLiteral("point")).toString();
            request.action = pointActionFromString(
                item.value(QStringLiteral("action"), QStringLiteral("Write")).toString());
            request.value = item.value(QStringLiteral("value"));
            request.raw = item.value(QStringLiteral("raw"));
            const CommandResult command = m_gateway->submit(request);
            result.commands.append(command);
            result.code = command.code;
        } else {
            result.code = GwCommandNotFound;
        }
        if (result.code != Ok)
            return result;
    }
    return result;
}

EventExecutionResult EventMethodExecutor::executeBySlot(const QString &typeId, int slot,
                                                        const QVariantMap &params) const
{
    EventPayload payload;
    payload.methodSlot = slot;
    payload.params = params;
    return execute(typeId, payload);
}

int EventMethodExecutor::executeRawFrame(const EventMethodSpec &spec, const QVariantMap &params,
                                         QList<CommandResult> &commands) const
{
    QByteArray frame;
    if (spec.frameKind == EventFrameKind::ArtNetDmx) {
        // ArtNet：只填域、通道、值，报文按标准组织。
        const int domain = qBound(0, params.value(QStringLiteral("domain")).toInt(), 255);
        const int channel = qBound(0, params.value(QStringLiteral("channel")).toInt(), 511);
        const int value = qBound(0, params.value(QStringLiteral("value")).toInt(), 255);
        // 域拆成子网与网络号（Universe = Sub-Net × 128 + Net）。
        const quint8 subUni = static_cast<quint8>((domain >> 7) & 0x0F);
        const quint8 net = static_cast<quint8>(domain & 0x7F);
        // ArtDMX 数据区固定 512 通道，值落在指定通道上，其余为 0。
        QByteArray data(512, '\0');
        data[channel] = static_cast<char>(value);
        frame = buildArtNetDmxPacket(nextArtNetSequence(), 0, subUni, net, data);
    } else {
        // 通用方法：事件内容就是填入的若干十六进制字节。
        QByteArray data = parseHexBytes(params.value(QStringLiteral("payload")).toString());
        const QVariant countValue = params.value(QStringLiteral("byteCount"));
        if (countValue.isValid() && countValue.toInt() > 0) {
            const int count = countValue.toInt();
            if (data.size() > count)
                data.truncate(count);
            else
                data.resize(count, '\0');
        }
        frame = data;
    }

    if (frame.isEmpty())
        return GwBadFrame;
    if (!m_gateway)
        return GwGatewayUnavailable;

    CommandRequest request;
    request.gatewayId = m_gateway->id();
    request.rawFrame = frame;
    const CommandResult command = m_gateway->submit(request);
    commands.append(command);
    return command.code;
}

int EventMethodExecutor::executeOne(const QString &typeId, const QString &method,
                                    const QVariantMap &params, QList<CommandResult> &commands,
                                    int *slot) const
{
    const EventMethodRegistry &registry = EventMethodRegistry::instance();
    const EventMethodSpec spec = registry.find(typeId, method);
    if (!spec.isValid())
        return GwCommandNotFound;
    if (slot)
        *slot = spec.slot;

    QVariantMap effective = params;
    applyParamDefaults(spec, effective);
    int code = registry.validateParams(spec, effective);
    if (code != Ok)
        return code;

    // 直接构造报文的方法（ArtNet / 通用十六进制）：不经过点位。
    if (spec.frameKind != EventFrameKind::Point)
        return executeRawFrame(spec, effective, commands);

    for (const PointBinding &binding : spec.bindings) {
        const QString pointName = binding.resolvePointName(effective);
        if (pointName.isEmpty())
            return GwBadFrame;
        const ControlPointSpec *point = m_table->findPoint(pointName);
        if (!point)
            return GwPointNotFound;

        if (binding.valueType == BindingValueType::String) {
            if (binding.action == PointAction::Read)
                return GwBadFrame;
            const QString lengthName = lengthPointNameFor(pointName);
            if (lengthName.isEmpty())
                return GwBadFrame;
            const ControlPointSpec *lengthPoint = m_table->findPoint(lengthName);
            if (!lengthPoint)
                return GwPointNotFound;
            if (!point->writable || !lengthPoint->writable)
                return GwPointReadOnly;
            if (point->kind != IoKind::AO || lengthPoint->kind != IoKind::AO)
                return GwBadFrame;

            bool ok = false;
            const QString text = evaluateStringExpr(binding.valueExpr, effective, &ok);
            if (!ok)
                return GwBadFrame;
            int byteCount = 0;
            const QVector<quint16> registers = encodeModbusString(text, point->registerCount(), &ok, &byteCount);
            if (!ok)
                return GwBadFrame;

            CommandRequest dataRequest;
            dataRequest.gatewayId = m_gateway->id();
            dataRequest.point = pointName;
            dataRequest.action = PointAction::Write;
            dataRequest.registers = registers;
            CommandResult dataResult = m_gateway->submit(dataRequest);
            commands.append(dataResult);
            if (dataResult.code != Ok)
                return dataResult.code;
            // 长度由方法表中的 fileNameLen 绑定写入，避免重复下发。
            continue;
        }

        CommandRequest request;
        request.gatewayId = m_gateway->id();
        request.point = pointName;
        request.action = binding.action;
        // 协议级地址：起始地址来自参数（如 params.address），覆盖点位地址。
        if (!binding.addressExpr.isEmpty()) {
            bool ok = false;
            const QVariant addressValue = evaluateNumericExpr(binding.addressExpr, effective, &ok);
            const double address = addressValue.toDouble(&ok);
            if (!ok)
                return GwBadFrame;
            request.address = qMax(0, qRound(address));
        }
        // 协议级从机地址（MBAP 单元标识符）：覆盖网关点表里的默认地址。
        // 留空表示用网关配置的地址，不覆盖。
        if (!binding.slaveExpr.isEmpty()) {
            bool ok = false;
            const QVariant slaveValue = evaluateNumericExpr(binding.slaveExpr, effective, &ok);
            const double slave = slaveValue.toDouble(&ok);
            if (ok)
                request.slaveId = qBound(0, qRound(slave), 255);
        }
        // 协议级功能码：覆盖按点位类型推导的功能码；留空则用推导值。
        if (!binding.functionCodeExpr.isEmpty()) {
            bool ok = false;
            const QVariant fcValue = evaluateNumericExpr(binding.functionCodeExpr, effective, &ok);
            const double fc = fcValue.toDouble(&ok);
            if (ok)
                request.functionCode = qBound(0, qRound(fc), 0xFF);
        }
        // 协议（Modbus TCP / Modbus RTU）：覆盖网关配置的协议。
        if (!binding.transportExpr.isEmpty()) {
            bool ok = false;
            const QVariant transportValue = evaluateStringExpr(binding.transportExpr, effective, &ok);
            if (ok)
                request.transport = transportValue.toString();
        }
        if (binding.action != PointAction::Read) {
            bool ok = false;
            const QVariant evaluated = evaluateNumericExpr(binding.valueExpr, effective, &ok);
            if (!ok)
                return GwBadFrame;
            const double engineering = evaluated.toDouble(&ok);
            if (!ok)
                return GwBadFrame;
            request.value = engineering;
            // 块写（FC16）：单寄存器也按写多个寄存器下发，与设备协议一致。
            // 功能码选了「写单个寄存器」(0x06) 时走单值分支（帧格式不同）。
            if (binding.blockWrite && request.functionCode != 0x06)
                request.registers.append(static_cast<quint16>(qBound(0.0, engineering, 65535.0)));
        }
        CommandResult command = m_gateway->submit(request);
        commands.append(command);
        code = command.code;
        if (code != Ok)
            return code;
    }
    return Ok;
}

} // namespace ls
