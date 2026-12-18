#include "lightshow/EventMethod.h"
#include "lightshow/PointTablePlugin.h"

#include <QObject>

namespace {

using ls::ControlPointSpec;
using ls::ControlPointTable;
using ls::IoDataType;
using ls::IoKind;

ControlPointSpec ao(const QString &name, int address, double scale = 1.0,
                    IoDataType type = IoDataType::U16, int blockRegisters = 1)
{
    ControlPointSpec point;
    point.name = name;
    point.kind = IoKind::AO;
    point.address = address;
    point.writable = true;
    point.scale = scale;
    point.dataType = type;
    point.blockRegisters = blockRegisters;
    point.category = name.section(QLatin1Char('.'), 0, 0);
    return point;
}

ControlPointSpec doPoint(const QString &name, int address)
{
    ControlPointSpec point;
    point.name = name;
    point.kind = IoKind::DO;
    point.address = address;
    point.writable = true;
    point.dataType = IoDataType::Bit;
    point.category = name.section(QLatin1Char('.'), 0, 0);
    return point;
}

ControlPointSpec di(const QString &name, int address)
{
    ControlPointSpec point;
    point.name = name;
    point.kind = IoKind::DI;
    point.address = address;
    point.dataType = IoDataType::Bit;
    point.category = name.section(QLatin1Char('.'), 0, 0);
    return point;
}

void add(ControlPointTable &table, const ControlPointSpec &point)
{
    if (!table.findPoint(point.name))
        table.points.append(point);
}

ControlPointTable makeStandardTable()
{
    ControlPointTable table;
    table.enabled = true;
    table.transport = QStringLiteral("control");
    table.slaveId = 1;
    table.timeoutMs = 1000;
    table.intervalMs = 5000;

    // 方法槽位点：内置类型与插件提供的类型都算进来
    // （buildAllMethodPointTables 会带上插件注册的方法）。
    const ls::EventMethodRegistry &registry = ls::EventMethodRegistry::instance();
    const QHash<QString, ControlPointTable> methodTables = registry.buildAllMethodPointTables();
    for (auto it = methodTables.constBegin(); it != methodTables.constEnd(); ++it)
        ls::mergeControlPointTable(&table, it.value(), true);

    // 音视频
    add(table, ao(QStringLiteral("av.player.fileNameLen"), 10));
    add(table, ao(QStringLiteral("av.player.fileNameData"), 11, 1.0, IoDataType::U16, 64));
    add(table, doPoint(QStringLiteral("av.player.play"), 0));
    add(table, doPoint(QStringLiteral("av.player.stop"), 1));
    add(table, doPoint(QStringLiteral("av.player.pause"), 2));
    add(table, doPoint(QStringLiteral("av.player.mute"), 3));
    add(table, doPoint(QStringLiteral("av.player.loop"), 4));
    add(table, ao(QStringLiteral("av.player.seekMs"), 0, 1.0, IoDataType::U32));
    add(table, ao(QStringLiteral("av.player.volume"), 2, 0.01));

    // 音视频播放命令寄存器：起始地址从 01 起顺序分配（与卡片 guid 无关）。
    // 事件按 Modbus TCP 写单个寄存器（FC16）下发，数据即事件参数值。
    for (int address = 1; address <= 16; ++address) {
        add(table, ao(QStringLiteral("av.cmd.a%1").arg(address, 2, 10, QChar('0')), address));
    }

    // 电源
    add(table, doPoint(QStringLiteral("power.all.on"), 200));
    add(table, doPoint(QStringLiteral("power.all.off"), 201));
    for (int ch = 1; ch <= 8; ++ch) {
        add(table, doPoint(QStringLiteral("power.ch%1.on").arg(ch), ch - 1));
        add(table, doPoint(QStringLiteral("power.ch%1.off").arg(ch), 99 + ch));
        add(table, di(QStringLiteral("power.ch%1.state").arg(ch), ch - 1));
    }

    // 灯光
    add(table, ao(QStringLiteral("light.scene.id"), 100));
    add(table, ao(QStringLiteral("light.cue.id"), 101));
    add(table, ao(QStringLiteral("light.cue.fileNameLen"), 600));
    add(table, ao(QStringLiteral("light.cue.fileNameData"), 601, 1.0, IoDataType::U16, 64));
    add(table, ao(QStringLiteral("light.cue.fps"), 700));
    add(table, ao(QStringLiteral("light.cue.startMs"), 701, 1.0, IoDataType::U32));
    add(table, doPoint(QStringLiteral("light.cue.loop"), 320));
    add(table, doPoint(QStringLiteral("light.cue.play"), 321));
    add(table, doPoint(QStringLiteral("light.cue.stop"), 322));
    add(table, doPoint(QStringLiteral("light.cue.pause"), 323));
    add(table, doPoint(QStringLiteral("light.blackout"), 300));
    for (int ch = 1; ch <= 64; ++ch) {
        add(table, ao(QStringLiteral("light.dimmer.%1").arg(ch), ch - 1, 0.01));
        add(table, doPoint(QStringLiteral("light.strobe.%1").arg(ch), 309 + ch));
        add(table, ao(QStringLiteral("light.fade.%1.target").arg(ch), 399 + ch, 0.01));
        add(table, ao(QStringLiteral("light.fade.%1.ms").arg(ch), 499 + ch, 1.0, IoDataType::U32));
    }
    for (int ch = 1; ch <= 16; ++ch) {
        const int base = 200 + 3 * (ch - 1);
        add(table, ao(QStringLiteral("light.color.%1.r").arg(ch), base));
        add(table, ao(QStringLiteral("light.color.%1.g").arg(ch), base + 1));
        add(table, ao(QStringLiteral("light.color.%1.b").arg(ch), base + 2));
    }

    // 音响
    add(table, ao(QStringLiteral("sound.dsp.fileNameLen"), 800));
    add(table, ao(QStringLiteral("sound.dsp.fileNameData"), 801, 1.0, IoDataType::U16, 64));
    add(table, doPoint(QStringLiteral("sound.dsp.load"), 500));
    add(table, ao(QStringLiteral("sound.eq.preset"), 400));
    add(table, doPoint(QStringLiteral("sound.player.play"), 600));
    add(table, doPoint(QStringLiteral("sound.player.stop"), 601));
    add(table, doPoint(QStringLiteral("sound.player.pause"), 602));
    add(table, ao(QStringLiteral("sound.player.seekMs"), 600, 1.0, IoDataType::U32));
    for (int input = 1; input <= 8; ++input) {
        add(table, ao(QStringLiteral("sound.input.%1.gain").arg(input), input - 1, 0.01));
        for (int output = 1; output <= 8; ++output) {
            const int cross = 1000 + (input - 1) * 8 + (output - 1);
            add(table, doPoint(QStringLiteral("sound.matrix.in%1.out%2.route").arg(input).arg(output), cross));
            add(table, ao(QStringLiteral("sound.matrix.in%1.out%2.gain").arg(input).arg(output),
                          2000 + (input - 1) * 8 + (output - 1), 0.01));
        }
    }
    for (int ch = 1; ch <= 8; ++ch) {
        add(table, ao(QStringLiteral("sound.output.%1.gain").arg(ch), 99 + ch, 0.01));
        add(table, ao(QStringLiteral("sound.zone%1.volume").arg(ch), 299 + ch, 0.01));
        add(table, doPoint(QStringLiteral("sound.zone%1.mute").arg(ch), 399 + ch));
    }

    // 激光
    add(table, ao(QStringLiteral("laser.pattern.id"), 200));
    add(table, ao(QStringLiteral("laser.scan.speed"), 201, 0.01));
    add(table, di(QStringLiteral("laser.interlock"), 0));
    for (int ch = 1; ch <= 8; ++ch) {
        add(table, doPoint(QStringLiteral("laser.ch%1.enable").arg(ch), ch - 1));
        add(table, ao(QStringLiteral("laser.ch%1.power").arg(ch), 99 + ch, 0.01));
    }

    // 机械（仅开关）
    for (int ch = 1; ch <= 16; ++ch) {
        add(table, doPoint(QStringLiteral("mech.ch%1.on").arg(ch), ch - 1));
        add(table, doPoint(QStringLiteral("mech.ch%1.off").arg(ch), 99 + ch));
    }

    // 水火特效（仅水泵/阀门开关）
    for (int ch = 1; ch <= 16; ++ch) {
        add(table, doPoint(QStringLiteral("water.pump%1.on").arg(ch), ch - 1));
        add(table, doPoint(QStringLiteral("water.pump%1.off").arg(ch), 99 + ch));
        add(table, doPoint(QStringLiteral("water.valve%1.open").arg(ch), 199 + ch));
        add(table, doPoint(QStringLiteral("water.valve%1.close").arg(ch), 299 + ch));
    }

    // LED 屏
    add(table, ao(QStringLiteral("led.processor.input"), 0));
    add(table, ao(QStringLiteral("led.processor.mode"), 1));
    for (int screen = 1; screen <= 8; ++screen) {
        add(table, doPoint(QStringLiteral("led.screen%1.on").arg(screen), screen - 1));
        add(table, doPoint(QStringLiteral("led.screen%1.off").arg(screen), 99 + screen));
        add(table, ao(QStringLiteral("led.screen%1.program").arg(screen), screen - 1));
        add(table, ao(QStringLiteral("led.screen%1.brightness").arg(screen), 99 + screen, 0.01));
        add(table, doPoint(QStringLiteral("led.screen%1.play").arg(screen), 199 + screen));
        add(table, doPoint(QStringLiteral("led.screen%1.stop").arg(screen), 299 + screen));
        add(table, doPoint(QStringLiteral("led.screen%1.pause").arg(screen), 399 + screen));
        add(table, ao(QStringLiteral("led.screen%1.seekMs").arg(screen), 199 + screen, 1.0, IoDataType::U32));
    }

    return table;
}

} // namespace

class StandardPointTablePlugin : public QObject, public ls::IPointTablePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LS_POINTTABLEPLUGIN_IID)
    Q_INTERFACES(ls::IPointTablePlugin)

public:
    QString id() const override { return QStringLiteral("standard"); }
    QString name() const override { return QStringLiteral("标准 Modbus 点表"); }
    QString version() const override { return QStringLiteral("1.0.0"); }
    QString description() const override
    {
        return QStringLiteral("包含全部事件方法槽位与常用参数点位");
    }
    QStringList supportedEventTypes() const override { return ls::eventMethodTypeIds(); }
    ControlPointTable pointTable() const override { return makeStandardTable(); }
};

#include "standard_plugin.moc"
