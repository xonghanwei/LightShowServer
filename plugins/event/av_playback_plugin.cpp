#include "lightshow/ComponentPlugin.h"

#include <QObject>
#include <QStringList>

namespace {

/**
 * 一张音视频播放事件卡片。
 * - cardId：卡片 guid，按标准全局唯一（UUID），全局不会重复；
 *   后面再补卡片也不会撞。
 * - address：Modbus 起始地址，从 01 开始顺序分配，与 guid 无关
 *   （补卡片时继续往下排地址即可）。
 * - typeId：内部类型键，稳定可读（项目文件里按它保存事件），不是 guid。
 */
struct AvPlaybackCard {
    const char *cardId;      // 卡片 guid（标准全局唯一 ID）
    int address;             // Modbus 起始地址（01 起顺序）
    const char *typeId;      // 内部类型键
    const char *name;        // 卡片名称（事件名称）
    const char *toolTip;     // 卡片说明
};

/** 音视频播放事件的 16 条指令。 */
const AvPlaybackCard kAvPlaybackCards[] = {
    { "1899785d-eacf-473b-aa3d-ee2408173b63", 1,  "av.cmd.loadfile",   "加载文件",   "选择要播放的音视频文件" },
    { "8f65d601-a382-4fe6-8735-78c812c079e6", 2,  "av.cmd.seek",       "SEEK",       "跳转到指定时间位置" },
    { "f0cfea3a-6a8c-4a66-8895-5aa3cffffac5", 3,  "av.cmd.play",       "播放开关",   "播放 / 暂停切换" },
    { "8e2818e2-5550-4a68-a17c-e0988b391bed", 4,  "av.cmd.pause",      "暂停",       "暂停播放" },
    { "bfd17c16-2743-43f8-8c2a-236cfe9a64f6", 5,  "av.cmd.prevnext",   "上/下一个",  "切换上一个 / 下一个文件" },
    { "1b1718c2-1fe0-4825-a608-a085b7008967", 6,  "av.cmd.mute",       "静音开关",   "静音开关" },
    { "c74a547a-3620-4fc0-9d64-16f3c2187f66", 7,  "av.cmd.secondary",  "副屏开关",   "副屏显示开关" },
    { "15a8af4d-64f8-4be6-aa30-1ddd443cbd76", 8,  "av.cmd.fadein",     "淡入开关",   "画面淡入开关" },
    { "ccdb6b20-b773-4c8e-8200-47b2368c2842", 9,  "av.cmd.fadeout",    "淡出开关",   "画面淡出开关" },
    { "df944386-3434-4f9f-a5f9-05e9c91672e7", 10, "av.cmd.midi",       "MIDI开关",   "MIDI 控制开关" },
    { "b190d77d-a9ac-4543-ab48-4812a1f6b7db", 11, "av.cmd.timecode",   "时间码开关", "时间码显示开关" },
    { "d05b30c2-6c46-430f-abbc-afcb0772cc56", 12, "av.cmd.fullscreen", "全屏开关",   "全屏显示开关" },
    { "90075fb0-ee67-4d23-9cd5-068ec344efb4", 13, "av.cmd.snapshot",   "快照",       "抓取当前画面快照" },
    { "e9dd7ce8-4e88-425c-9908-43fe1476c08c", 14, "av.cmd.volume",     "音量",       "设置播放音量" },
    { "3df8da2a-7bd2-4a9c-a93f-b36d5f92fb73", 15, "av.cmd.speed",      "变速",       "设置播放速度" },
    { "f86476b8-c2ae-4e3a-b11f-dc383e07f8e9", 16, "av.cmd.listmode",   "列表模式",   "播放列表显示模式" },
};

const AvPlaybackCard *cardOf(const QString &typeId)
{
    for (const AvPlaybackCard &card : kAvPlaybackCards) {
        if (typeId == QLatin1String(card.typeId))
            return &card;
    }
    return nullptr;
}

/** 写命令寄存器的点表点位名：按起始地址命名（av.cmd.aNN）。 */
QString commandPointName(int address)
{
    return QStringLiteral("av.cmd.a%1").arg(address, 2, 10, QLatin1Char('0'));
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
     *   帧头 00 00 00 00 00 06 | 从机地址 01 | 功能码 10 | 起始地址
     *   | 寄存器数量 00 01 | 寄存器长度 01 | 数据（参数值）
     * 起始地址从 01 起顺序分配（与卡片 guid 无关），寄存器数据在属性页里可改。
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
        spec.params.insert(QStringLiteral("address"), addressParam(card->address));
        spec.params.insert(QStringLiteral("value"), valueParam());

        ls::PointBinding binding;
        binding.pointName = commandPointName(card->address);
        binding.action = ls::PointAction::Write;
        binding.valueExpr = QStringLiteral("params.value");
        binding.valueType = ls::BindingValueType::Numeric;
        // 起始地址来自参数（默认该卡片的地址），按 FC16 写单个寄存器。
        binding.addressExpr = QStringLiteral("params.address");
        binding.blockWrite = true;
        spec.bindings.append(binding);
        return { spec };
    }

    /** 默认触发内容：方法 + 起始地址（01 起顺序）+ 寄存器数据。 */
    ls::EventPayload defaultEventPayload(const QString &typeId) const override
    {
        const AvPlaybackCard *card = cardOf(typeId);
        if (!card)
            return ls::EventPayload();
        ls::EventPayload payload;
        payload.method = QStringLiteral("writeCommand");
        payload.methodSlot = 1;
        payload.params.insert(QStringLiteral("address"), card->address);
        payload.params.insert(QStringLiteral("value"), 0);
        return payload;
    }

    ls::UiVisualSpec defaultEventUi(const QString &typeId) const override
    {
        ls::UiVisualSpec ui = ls::defaultEventUi(typeId);
        const AvPlaybackCard *card = cardOf(typeId);
        ui.name = card ? QString::fromUtf8(card->name) : typeId;
        // 卡片 id（guid）：标准全局唯一 ID，补卡片也不会重复。
        ui.id = card ? QString::fromLatin1(card->cardId) : typeId;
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
