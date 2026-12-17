#include "lightshow/ComponentPlugin.h"

#include <QObject>

namespace {

const QString kEventType = QStringLiteral("ui.custom.event");

} // namespace

/** 演示事件插件：提供一个可绘制、可由 UI 属性创建的自定义事件类型。 */
class DemoEventPlugin : public QObject, public ls::IEventPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LS_EVENTPLUGIN_IID)
    Q_INTERFACES(ls::IEventPlugin)

public:
    QString id() const override { return QStringLiteral("ls-events-demo"); }
    QString name() const override { return QStringLiteral("演示事件插件"); }
    QString version() const override { return QStringLiteral("1.0.0"); }
    QString description() const override
    {
        return QStringLiteral("提供 ui.custom.event 类型及其默认 UI 属性");
    }

    QStringList eventTypeIds() const override { return { kEventType }; }

    ls::UiVisualSpec defaultEventUi(const QString &typeId) const override
    {
        ls::UiVisualSpec ui = ls::defaultEventUi(typeId);
        ui.name = QStringLiteral("自定义演示事件");
        ui.color = QColor(QStringLiteral("#7B1FA2"));
        ui.background = QColor(QStringLiteral("#F3E5F5"));
        ui.borderColor = QColor(QStringLiteral("#6A1B9A"));
        ui.textColor = QColor(QStringLiteral("#FFFFFF"));
        ui.sizePx = QSizeF(150.0, 44.0);
        ui.shape = ls::UiShape::RoundedRect;
        ui.radiusPx = 8;
        ui.toolTip = QStringLiteral("插件事件：可拖拽、可按 UI 属性绘制");
        return ui;
    }
};

#include "event_plugin.moc"
