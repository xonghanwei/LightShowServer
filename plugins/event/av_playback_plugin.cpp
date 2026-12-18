#include "lightshow/ComponentPlugin.h"

#include <QObject>
#include <QStringList>

namespace {

/** 一张音视频播放事件卡片：guid 与名称来自设备指令表。 */
struct AvPlaybackCard {
    int guid;              // 事件 guid：同时是 Modbus 起始地址
    const char *typeId;    // 事件类型 id（内含 guid，便于与设备协议对照）
    const char *name;      // 卡片名称（事件名称）
    const char *toolTip;   // 卡片说明
};

/** 音视频播放事件的 16 条指令（guid 1~16）。 */
const AvPlaybackCard kAvPlaybackCards[] = {
    { 1,  "av.g01.loadfile",   "加载文件",   "选择要播放的音视频文件" },
    { 2,  "av.g02.seek",       "SEEK",       "跳转到指定时间位置" },
    { 3,  "av.g03.play",       "播放开关",   "播放 / 暂停切换" },
    { 4,  "av.g04.pause",      "暂停",       "暂停播放" },
    { 5,  "av.g05.prevnext",   "上/下一个",  "切换上一个 / 下一个文件" },
    { 6,  "av.g06.mute",       "静音开关",   "静音开关" },
    { 7,  "av.g07.secondary",  "副屏开关",   "副屏显示开关" },
    { 8,  "av.g08.fadein",     "淡入开关",   "画面淡入开关" },
    { 9,  "av.g09.fadeout",    "淡出开关",   "画面淡出开关" },
    { 10, "av.g10.midi",       "MIDI开关",   "MIDI 控制开关" },
    { 11, "av.g11.timecode",   "时间码开关", "时间码显示开关" },
    { 12, "av.g12.fullscreen", "全屏开关",   "全屏显示开关" },
    { 13, "av.g13.snapshot",   "快照",       "抓取当前画面快照" },
    { 14, "av.g14.volume",     "音量",       "设置播放音量" },
    { 15, "av.g15.speed",      "变速",       "设置播放速度" },
    { 16, "av.g16.listmode",   "列表模式",   "播放列表显示模式" },
};

const AvPlaybackCard *cardOf(const QString &typeId)
{
    for (const AvPlaybackCard &card : kAvPlaybackCards) {
        if (typeId == QLatin1String(card.typeId))
            return &card;
    }
    return nullptr;
}

/** 写命令寄存器的点表点位名：av.cmd.gNN。 */
QString commandPointName(int guid)
{
    return QStringLiteral("av.cmd.g%1").arg(guid, 2, 10, QLatin1Char('0'));
}

/** 参数定义：起始地址（int）与寄存器数据（数值）。 */
QVariantMap addressParam(int defaultAddress)
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("int"));
    def.insert(QStringLiteral("required"), true);
    def.insert(QStringLiteral("min"), 0);
    def.insert(QStringLiteral("max"), 65535);
    def.insert(QStringLiteral("default"), defaultAddress);
    def.insert(QStringLiteral("label"), QStringLiteral("起始地址"));
    return def;
}

QVariantMap valueParam()
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("number"));
    def.insert(QStringLiteral("required"), true);
    def.insert(QStringLiteral("min"), 0);
    def.insert(QStringLiteral("max"), 65535);
    def.insert(QStringLiteral("default"), 0);
    def.insert(QStringLiteral("label"), QStringLiteral("寄存器数据"));
    return def;
}

} // namespace

/**
 * 音视频播放事件插件：提供 16 张事件卡片（guid 1~16）。
 * 每张卡片是一个独立的事件类型，可直接拖进「音视频播放」队列。
 */
class AvPlaybackEventPlugin : public QObject, public ls::IEventPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LS_EVENTPLUGIN_IID)
    Q_INTERFACES(ls::IEventPlugin)

public:
    QString id() const override { return QStringLiteral("ls-events-av-playback"); }
    QString name() const override { return QStringLiteral("音视频播放事件"); }
    QString version() const override { return QStringLiteral("1.0.0"); }
    QString description() const override
    {
        return QStringLiteral("音视频播放设备的 16 条指令（guid 1~16）：加载文件、SEEK、播放开关等");
    }

    QStringList eventTypeIds() const override
    {
        QStringList ids;
        for (const AvPlaybackCard &card : kAvPlaybackCards)
            ids.append(QString::fromLatin1(card.typeId));
        return ids;
    }

    /** 与内置「音视频播放」事件同属一个分类页签。 */
    QString category(const QString &typeId) const override
    {
        Q_UNUSED(typeId)
        return QStringLiteral("音视频");
    }

    /** 这些卡片可放进内置的「音视频播放」队列。 */
    QStringList compatibleQueueTypes(const QString &eventTypeId) const override
    {
        Q_UNUSED(eventTypeId)
        return { QStringLiteral("av") };
    }

    /**
     * 写命令寄存器的方法：Modbus TCP 帧格式
     *   帧头 00 00 00 00 00 06 | 从机地址 01 | 功能码 10 | 起始地址（= guid）
     *   | 寄存器数量 00 01 | 寄存器长度 01 | 数据（参数值）
     * 起始地址与寄存器数据在属性页里可改，默认值按卡片 guid 预置。
     */
    QList<ls::EventMethodSpec> eventMethods(const QString &typeId) const override
    {
        const AvPlaybackCard *card = cardOf(typeId);
        if (!card)
            return {};

        ls::EventMethodSpec spec;
        spec.typeId = typeId;
        spec.method = QStringLiteral("writeCommand");
        spec.displayName = QString::fromUtf8(card->name);
        spec.slot = 1;
        // 写寄存器本身就是触发动作：不再追加槽位触发点（多发一帧线圈脉冲）。
        spec.withoutTriggerPoint = true;
        spec.params.insert(QStringLiteral("address"), addressParam(card->guid));
        spec.params.insert(QStringLiteral("value"), valueParam());

        ls::PointBinding binding;
        binding.pointName = commandPointName(card->guid);
        binding.action = ls::PointAction::Write;
        binding.valueExpr = QStringLiteral("params.value");
        binding.valueType = ls::BindingValueType::Numeric;
        // 起始地址来自参数（默认 guid），按 FC16 写单个寄存器。
        binding.addressExpr = QStringLiteral("params.address");
        binding.blockWrite = true;
        spec.bindings.append(binding);
        return { spec };
    }

    /** 默认触发内容：方法 + 起始地址（guid）+ 寄存器数据。 */
    ls::EventPayload defaultEventPayload(const QString &typeId) const override
    {
        const AvPlaybackCard *card = cardOf(typeId);
        if (!card)
            return ls::EventPayload();
        ls::EventPayload payload;
        payload.method = QStringLiteral("writeCommand");
        payload.methodSlot = 1;
        payload.params.insert(QStringLiteral("address"), card->guid);
        payload.params.insert(QStringLiteral("value"), 0);
        return payload;
    }

    ls::UiVisualSpec defaultEventUi(const QString &typeId) const override
    {
        ls::UiVisualSpec ui = ls::defaultEventUi(typeId);
        const AvPlaybackCard *card = cardOf(typeId);
        ui.name = card ? QString::fromUtf8(card->name) : typeId;
        // 卡片 id 按 guid 配置：全局唯一，外部按它引用卡片；
        // 事件实例 id 由它派生（av.g01.loadfile.1、.2…），跨项目也不会撞。
        ui.id = typeId;
        ui.color = QColor(QStringLiteral("#4A90E2"));
        ui.background = QColor(QStringLiteral("#EAF2FB"));
        ui.borderColor = QColor(QStringLiteral("#2F6FBF"));
        ui.textColor = QColor(QStringLiteral("#FFFFFF"));
        ui.sizePx = QSizeF(150.0, 44.0);
        ui.shape = ls::UiShape::RoundedRect;
        ui.radiusPx = 6;
        ui.toolTip = card ? QString::fromUtf8(card->toolTip) : QString();
        return ui;
    }
};

#include "av_playback_plugin.moc"
