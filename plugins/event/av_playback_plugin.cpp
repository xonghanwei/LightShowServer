#include "lightshow/ComponentPlugin.h"

#include <QObject>
#include <QStringList>

namespace {

/** 一张音视频播放事件卡片：guid 与名称来自设备指令表。 */
struct AvPlaybackCard {
    const char *typeId;   // 事件类型 id（内含 guid，便于与设备协议对照）
    const char *name;     // 卡片名称（事件名称）
    const char *toolTip;  // 卡片说明
};

/** 音视频播放事件的 16 条指令（guid 1~16）。 */
const AvPlaybackCard kAvPlaybackCards[] = {
    { "av.g01.loadfile",  "加载文件",   "选择要播放的音视频文件" },
    { "av.g02.seek",      "SEEK",       "跳转到指定时间位置" },
    { "av.g03.play",      "播放开关",   "播放 / 暂停切换" },
    { "av.g04.pause",     "暂停",       "暂停播放" },
    { "av.g05.prevnext",  "上/下一个",  "切换上一个 / 下一个文件" },
    { "av.g06.mute",      "静音开关",   "静音开关" },
    { "av.g07.secondary", "副屏开关",   "副屏显示开关" },
    { "av.g08.fadein",    "淡入开关",   "画面淡入开关" },
    { "av.g09.fadeout",   "淡出开关",   "画面淡出开关" },
    { "av.g10.midi",      "MIDI开关",   "MIDI 控制开关" },
    { "av.g11.timecode",  "时间码开关", "时间码显示开关" },
    { "av.g12.fullscreen", "全屏开关",  "全屏显示开关" },
    { "av.g13.snapshot",  "快照",       "抓取当前画面快照" },
    { "av.g14.volume",    "音量",       "设置播放音量" },
    { "av.g15.speed",     "变速",       "设置播放速度" },
    { "av.g16.listmode",  "列表模式",   "播放列表显示模式" },
};

const AvPlaybackCard *cardOf(const QString &typeId)
{
    for (const AvPlaybackCard &card : kAvPlaybackCards) {
        if (typeId == QLatin1String(card.typeId))
            return &card;
    }
    return nullptr;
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
