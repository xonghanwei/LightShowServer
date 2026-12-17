#include "lightshow/ComponentPlugin.h"

#include <QObject>

namespace {

const QString kQueueType = QStringLiteral("ui.custom.queue");

} // namespace

/** 演示队列插件：提供一个可绘制、可容纳插件事件的自定义队列类型。 */
class DemoQueuePlugin : public QObject, public ls::IQueuePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LS_QUEUEPLUGIN_IID)
    Q_INTERFACES(ls::IQueuePlugin)

public:
    QString id() const override { return QStringLiteral("ls-queues-demo"); }
    QString name() const override { return QStringLiteral("演示队列插件"); }
    QString version() const override { return QStringLiteral("1.0.0"); }
    QString description() const override
    {
        return QStringLiteral("提供 ui.custom.queue 类型及其默认 UI 属性");
    }

    QStringList queueTypeIds() const override { return { kQueueType }; }

    QStringList allowedEventTypes(const QString &queueTypeId) const override
    {
        Q_UNUSED(queueTypeId)
        return { QStringLiteral("ui.custom.event"), QStringLiteral("light"),
                 QStringLiteral("power") };
    }

    ls::UiVisualSpec defaultQueueUi(const QString &typeId) const override
    {
        ls::UiVisualSpec ui = ls::defaultQueueUi(typeId);
        ui.name = QStringLiteral("自定义演示轨道");
        ui.color = QColor(QStringLiteral("#1976D2"));
        ui.background = QColor(QStringLiteral("#EAF2FB"));
        ui.borderColor = QColor(QStringLiteral("#1565C0"));
        ui.textColor = QColor(QStringLiteral("#0D47A1"));
        ui.sizePx = QSizeF(280.0, 64.0);
        ui.shape = ls::UiShape::Rectangle;
        ui.toolTip = QStringLiteral("插件轨道：UI 可按该描述创建并绘制");
        return ui;
    }
};

#include "queue_plugin.moc"
