#include "lightshow/PointTablePlugin.h"

#include <QObject>

namespace {

ls::ControlPointTable makeDemoTable()
{
    ls::ControlPointTable table;
    table.enabled = true;
    table.transport = QStringLiteral("control");
    table.slaveId = 1;
    table.timeoutMs = 1000;
    table.intervalMs = 5000;

    ls::ControlPointSpec light;
    light.name = QStringLiteral("light.dimmer.1");
    light.kind = ls::IoKind::AO;
    light.address = 0;
    light.writable = true;
    light.scale = 0.01;
    light.dataType = ls::IoDataType::U16;
    light.category = QStringLiteral("light");
    table.points.append(light);

    ls::ControlPointSpec power;
    power.name = QStringLiteral("power.main.on");
    power.kind = ls::IoKind::DO;
    power.address = 0;
    power.writable = true;
    power.dataType = ls::IoDataType::Bit;
    power.category = QStringLiteral("power");
    table.points.append(power);

    return table;
}

} // namespace

class DemoPointTablePlugin : public QObject, public ls::IPointTablePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LS_POINTTABLEPLUGIN_IID)
    Q_INTERFACES(ls::IPointTablePlugin)

public:
    QString id() const override { return QStringLiteral("demo"); }
    QString name() const override { return QStringLiteral("演示 Modbus 点表"); }
    QString version() const override { return QStringLiteral("1.0.0"); }
    QString description() const override { return QStringLiteral("仅包含 demo.json 使用的两个点位"); }
    QStringList supportedEventTypes() const override
    {
        return { QStringLiteral("light"), QStringLiteral("power") };
    }
    ls::ControlPointTable pointTable() const override { return makeDemoTable(); }
};

#include "demo_point_table_plugin.moc"
