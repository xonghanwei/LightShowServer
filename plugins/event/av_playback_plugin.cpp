#include "lightshow/ComponentPlugin.h"

#include <QObject>
#include <QStringList>

namespace {

/** 寄存器数据的取值方式：枚举（开/关、倍速、播放模式）或数值区间。 */
enum class ValueKind { Switch, Volume, Speed, ListMode, Raw };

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
    ValueKind valueKind;     // 寄存器数据的取值方式（开关 / 数值 / 枚举）
};

/** 音视频播放事件的 16 条指令。 */
const AvPlaybackCard kAvPlaybackCards[] = {
    { "1899785d-eacf-473b-aa3d-ee2408173b63", 1,  "av.cmd.loadfile",   "加载文件",   "选择要播放的音视频文件", ValueKind::Raw },
    { "8f65d601-a382-4fe6-8735-78c812c079e6", 2,  "av.cmd.seek",       "SEEK",       "跳转到指定时间位置", ValueKind::Raw },
    { "f0cfea3a-6a8c-4a66-8895-5aa3cffffac5", 3,  "av.cmd.play",       "播放开关",   "播放 / 暂停切换", ValueKind::Switch },
    { "8e2818e2-5550-4a68-a17c-e0988b391bed", 4,  "av.cmd.pause",      "暂停",       "暂停播放", ValueKind::Switch },
    { "bfd17c16-2743-43f8-8c2a-236cfe9a64f6", 5,  "av.cmd.prevnext",   "上/下一个",  "切换上一个 / 下一个文件", ValueKind::Switch },
    { "1b1718c2-1fe0-4825-a608-a085b7008967", 6,  "av.cmd.mute",       "静音开关",   "静音开关", ValueKind::Switch },
    { "c74a547a-3620-4fc0-9d64-16f3c2187f66", 7,  "av.cmd.secondary",  "副屏开关",   "副屏显示开关", ValueKind::Switch },
    { "15a8af4d-64f8-4be6-aa30-1ddd443cbd76", 8,  "av.cmd.fadein",     "淡入开关",   "画面淡入开关", ValueKind::Switch },
    { "ccdb6b20-b773-4c8e-8200-47b2368c2842", 9,  "av.cmd.fadeout",    "淡出开关",   "画面淡出开关", ValueKind::Switch },
    { "df944386-3434-4f9f-a5f9-05e9c91672e7", 10, "av.cmd.midi",       "MIDI开关",   "MIDI 控制开关", ValueKind::Switch },
    { "b190d77d-a9ac-4543-ab48-4812a1f6b7db", 11, "av.cmd.timecode",   "时间码开关", "时间码显示开关", ValueKind::Switch },
    { "d05b30c2-6c46-430f-abbc-afcb0772cc56", 12, "av.cmd.fullscreen", "全屏开关",   "全屏显示开关", ValueKind::Switch },
    { "90075fb0-ee67-4d23-9cd5-068ec344efb4", 13, "av.cmd.snapshot",   "快照",       "抓取当前画面快照", ValueKind::Switch },
    { "e9dd7ce8-4e88-425c-9908-43fe1476c08c", 14, "av.cmd.volume",     "音量",       "设置播放音量（0~99）", ValueKind::Volume },
    { "3df8da2a-7bd2-4a9c-a93f-b36d5f92fb73", 15, "av.cmd.speed",      "变速",       "设置播放速度（0.5~3.0 倍）", ValueKind::Speed },
    { "f86476b8-c2ae-4e3a-b11f-dc383e07f8e9", 16, "av.cmd.listmode",   "列表模式",   "播放列表显示模式", ValueKind::ListMode },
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
    def.insert(QStringLiteral("format"), QStringLiteral("hex"));   // Modbus 报文按十六进制填
    def.insert(QStringLiteral("bytes"), 2);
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

QVariantMap valueDef(ValueKind kind)
{
    QVariantMap def;
    def.insert(QStringLiteral("label"), QStringLiteral("寄存器数据"));
    switch (kind) {
    case ValueKind::Switch:
        // 开关类：汉字「开 / 关」，写进寄存器的是 1 / 0。
        def.insert(QStringLiteral("type"), QStringLiteral("choice"));
        def.insert(QStringLiteral("options"), QVariantList {
            QVariantMap { { QStringLiteral("value"), 1 }, { QStringLiteral("label"), QStringLiteral("开") } },
            QVariantMap { { QStringLiteral("value"), 0 }, { QStringLiteral("label"), QStringLiteral("关") } },
        });
        def.insert(QStringLiteral("default"), 1);
        break;
    case ValueKind::Volume:
        def.insert(QStringLiteral("type"), QStringLiteral("int"));
        def.insert(QStringLiteral("min"), 0);
        def.insert(QStringLiteral("max"), 99);
        def.insert(QStringLiteral("default"), 0);
        break;
    case ValueKind::Speed:
        // 倍速：显示 0.5~3.0，写进寄存器的是 ×10 的整数（5~30）。
        def.insert(QStringLiteral("type"), QStringLiteral("choice"));
        def.insert(QStringLiteral("options"), QVariantList {
            QVariantMap { { QStringLiteral("value"), 5 }, { QStringLiteral("label"), QStringLiteral("0.5 倍") } },
            QVariantMap { { QStringLiteral("value"), 10 }, { QStringLiteral("label"), QStringLiteral("1.0 倍") } },
            QVariantMap { { QStringLiteral("value"), 15 }, { QStringLiteral("label"), QStringLiteral("1.5 倍") } },
            QVariantMap { { QStringLiteral("value"), 20 }, { QStringLiteral("label"), QStringLiteral("2.0 倍") } },
            QVariantMap { { QStringLiteral("value"), 25 }, { QStringLiteral("label"), QStringLiteral("2.5 倍") } },
            QVariantMap { { QStringLiteral("value"), 30 }, { QStringLiteral("label"), QStringLiteral("3.0 倍") } },
        });
        def.insert(QStringLiteral("default"), 10);
        break;
    case ValueKind::ListMode:
        def.insert(QStringLiteral("type"), QStringLiteral("choice"));
        def.insert(QStringLiteral("options"), QVariantList {
            QVariantMap { { QStringLiteral("value"), 0 }, { QStringLiteral("label"), QStringLiteral("单曲循环") } },
            QVariantMap { { QStringLiteral("value"), 1 }, { QStringLiteral("label"), QStringLiteral("列表循环") } },
            QVariantMap { { QStringLiteral("value"), 2 }, { QStringLiteral("label"), QStringLiteral("随机播放") } },
            QVariantMap { { QStringLiteral("value"), 3 }, { QStringLiteral("label"), QStringLiteral("顺序播放") } },
        });
        def.insert(QStringLiteral("default"), 0);
        break;
    case ValueKind::Raw:
        def.insert(QStringLiteral("type"), QStringLiteral("int"));
        def.insert(QStringLiteral("min"), 0);
        def.insert(QStringLiteral("max"), 65535);
        def.insert(QStringLiteral("default"), 0);
        break;
    }
    return def;
}

/** MBAP 头里的固定字段：只读展示（由网关在发送时生成）。 */
QVariantMap readonlyParam(const QString &label, const QString &value)
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("readonly"));
    def.insert(QStringLiteral("label"), label);
    def.insert(QStringLiteral("default"), value);
    return def;
}

/** 只读的十六进制位（寄存器数量 01、寄存器长度 02 等）。 */
QVariantMap readonlyHexParam(const QString &label, int value, int bytes)
{
    QVariantMap def = readonlyParam(label, QString());
    def.insert(QStringLiteral("format"), QStringLiteral("hex"));
    def.insert(QStringLiteral("bytes"), bytes);
    def.insert(QStringLiteral("default"), value);
    return def;
}

/** 协议：Modbus TCP（带 MBAP 头）或 Modbus RTU（带 CRC16）。 */
QVariantMap transportParam()
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("choice"));
    def.insert(QStringLiteral("options"), QVariantList {
        QVariantMap { { QStringLiteral("value"), QStringLiteral("Modbus TCP") },
                      { QStringLiteral("label"), QStringLiteral("Modbus TCP（MBAP 头）") } },
        QVariantMap { { QStringLiteral("value"), QStringLiteral("Modbus RTU") },
                      { QStringLiteral("label"), QStringLiteral("Modbus RTU（CRC16）") } },
    });
    def.insert(QStringLiteral("default"), QStringLiteral("Modbus TCP"));
    def.insert(QStringLiteral("label"), QStringLiteral("协议"));
    return def;
}

/** 从机地址（= MBAP 单元标识符）：默认留空，由用户按设备填写；留空用网关配置。 */
QVariantMap slaveParam()
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("int"));
    def.insert(QStringLiteral("required"), false);
    def.insert(QStringLiteral("min"), 0);
    def.insert(QStringLiteral("max"), 247);
    def.insert(QStringLiteral("default"), QVariant());   // 留空：按设备填写
    def.insert(QStringLiteral("label"), QStringLiteral("从机地址"));
    def.insert(QStringLiteral("format"), QStringLiteral("hex"));
    def.insert(QStringLiteral("bytes"), 1);
    return def;
}

/** 功能码：写多个寄存器（0x10）或写单个寄存器（0x06）。 */
QVariantMap functionParam()
{
    QVariantMap def;
    def.insert(QStringLiteral("type"), QStringLiteral("choice"));
    def.insert(QStringLiteral("options"), QVariantList {
        QVariantMap { { QStringLiteral("value"), 16 }, { QStringLiteral("label"), QStringLiteral("10 写多个寄存器") } },
        QVariantMap { { QStringLiteral("value"), 6 }, { QStringLiteral("label"), QStringLiteral("06 写单个寄存器") } },
    });
    def.insert(QStringLiteral("default"), 16);
    def.insert(QStringLiteral("label"), QStringLiteral("功能码"));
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
        // Modbus 标准方法「写多个寄存器」(FC16)：TCP 与 RTU 共用同一套字段。
        spec.method = QStringLiteral("writeMultipleRegisters");
        spec.displayName = QString::fromUtf8(card->name);
        spec.slot = 1;
        // 写寄存器本身就是触发动作：不再追加槽位触发点（多发一帧线圈脉冲）。
        spec.withoutTriggerPoint = true;

        // 按 Modbus 帧格式留出字段位（报文一律按十六进制填写）：
        //   TCP：MBAP 头 7 字节（事务标识 2 + 协议标识 2 + 长度 2 + 单元标识 1）+ PDU
        //   RTU：单元标识 1 + PDU + CRC16 2
        spec.params.insert(QStringLiteral("transport"), transportParam());
        spec.params.insert(QStringLiteral("transactionId"),
                           readonlyParam(QStringLiteral("事务标识符"), QStringLiteral("自动递增")));
        spec.params.insert(QStringLiteral("protocolId"),
                           readonlyParam(QStringLiteral("协议标识符"), QStringLiteral("0000")));
        spec.params.insert(QStringLiteral("frameLength"),
                           readonlyParam(QStringLiteral("报文长度"), QStringLiteral("0006")));
        // 从机地址即单元标识符：默认留空，按设备填写；留空用网关配置。
        spec.params.insert(QStringLiteral("slave"), slaveParam());
        spec.params.insert(QStringLiteral("function"), functionParam());
        spec.params.insert(QStringLiteral("address"), addressParam(card->address));
        spec.params.insert(QStringLiteral("count"),
                           readonlyHexParam(QStringLiteral("寄存器数量"), 1, 2));
        spec.params.insert(QStringLiteral("length"),
                           readonlyHexParam(QStringLiteral("寄存器长度2^N"), 2, 1));
        // 寄存器数据：每类卡片有自己的取值约束（开/关、音量 0~99、倍速、播放模式）。
        spec.params.insert(QStringLiteral("value"), valueDef(card->valueKind));

        ls::PointBinding binding;
        binding.pointName = commandPointName(card->address);
        binding.action = ls::PointAction::Write;
        binding.valueExpr = QStringLiteral("params.value");
        binding.valueType = ls::BindingValueType::Numeric;
        // 协议字段来自参数：起始地址 / 从机地址 / 功能码。
        binding.addressExpr = QStringLiteral("params.address");
        binding.slaveExpr = QStringLiteral("params.slave");
        binding.functionCodeExpr = QStringLiteral("params.function");
        binding.transportExpr = QStringLiteral("params.transport");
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
        payload.method = QStringLiteral("writeMultipleRegisters");
        payload.methodSlot = 1;
        payload.params.insert(QStringLiteral("transport"), QStringLiteral("Modbus TCP"));
        payload.params.insert(QStringLiteral("transactionId"), QStringLiteral("自动递增"));
        payload.params.insert(QStringLiteral("protocolId"), QStringLiteral("0000"));
        payload.params.insert(QStringLiteral("frameLength"), QStringLiteral("0006"));
        payload.params.insert(QStringLiteral("slave"), QVariant());   // 从机地址留空，按设备填写
        payload.params.insert(QStringLiteral("function"), 16);
        payload.params.insert(QStringLiteral("address"), card->address);
        payload.params.insert(QStringLiteral("count"), 1);
        payload.params.insert(QStringLiteral("length"), 2);
        const QVariantMap valueSchema = valueDef(card->valueKind);
        payload.params.insert(QStringLiteral("value"),
                             valueSchema.value(QStringLiteral("default")));
        return payload;
    }

    ls::UiVisualSpec defaultEventUi(const QString &typeId) const override
    {
        ls::UiVisualSpec ui = ls::defaultEventUi(typeId);
        const AvPlaybackCard *card = cardOf(typeId);
        ui.name = card ? QString::fromUtf8(card->name) : typeId;
        // 卡片 id 按 guid 配置：标准全局唯一 ID，补卡片也不会重复。
        ui.id = card ? QString::fromLatin1(card->cardId) : typeId;
        // 主色（类型标签、选中态用队列色，这里只作默认主色）。
        ui.color = QColor(QStringLiteral("#4A90E2"));
        // 背景、边框、文字沿用默认约定：白底、淡灰边框、深色文字。
        // 未选中时事件卡片就是用 borderColor 画外框、用 textColor 画文字，
        // 这里给成白字/蓝框会与其它事件卡片不一致（白字看不清、外框一直蓝）。
        ui.sizePx = QSizeF(150.0, 44.0);
        ui.shape = ls::UiShape::RoundedRect;
        ui.radiusPx = 6;
        ui.toolTip = card ? QString::fromUtf8(card->toolTip) : QString();
        return ui;
    }
};

#include "av_playback_plugin.moc"
