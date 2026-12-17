#ifndef LS_EVENT_H
#define LS_EVENT_H

#include "Interfaces.h"

namespace ls {

/**
 * 事件公共基类：身份、颜色、触发时间、触发内容。
 * 具体事件类由类型注册表工厂创建；差异体现在默认属性与 payload 编码。
 */
class EventBase : public IEvent {
    Q_OBJECT
public:
    explicit EventBase(QString typeId, QObject *parent = nullptr);

    QString id() const override { return m_id; }
    void setId(const QString &id) override;
    QString name() const override { return m_name; }
    void setName(const QString &name) override;
    QString typeId() const override { return m_typeId; }
    QColor color() const override { return m_color; }
    void setColor(const QColor &color) override;
    qint64 triggerTimeMs() const override { return m_triggerTimeMs; }
    void setTriggerTimeMs(qint64 ms) override;
    EventPayload payload() const override { return m_payload; }
    void setPayload(const EventPayload &payload) override;
    bool enabled() const override { return m_enabled; }
    void setEnabled(bool enabled) override;
    bool triggerable() const override { return m_triggerable; }
    void setTriggerable(bool triggerable) override;

    UiVisualSpec uiSpec() const override { return m_ui; }
    void setUiSpec(const UiVisualSpec &spec) override;
    UiVisualSpec uiSnapshot() const override;

    QJsonObject toJson() const override;
    bool fromJson(const QJsonObject &obj) override;
    EventSnapshot snapshot() const override;

    QVariantMap attributes() const { return m_attributes; }
    void setAttribute(const QString &key, const QVariant &value);
    void refreshPayload();

protected:
    QString m_id;
    QString m_name;
    QString m_typeId;
    QColor m_color;
    qint64 m_triggerTimeMs = 0;
    bool m_enabled = true;              // 使能：未使能的事件不触发
    bool m_triggerable = true;          // 可触发：关闭时灰显且不触发，独立于使能
    QVariantMap m_attributes;
    EventPayload m_payload;
    UiVisualSpec m_ui;
};

#define LS_DECLARE_EVENT_CLASS(ClassName, TypeId)                              \
    class ClassName : public EventBase {                                        \
    public:                                                                     \
        explicit ClassName(QObject *parent = nullptr)                           \
            : EventBase(showTypeIdToString(TypeId), parent) {}                   \
    };

LS_DECLARE_EVENT_CLASS(AudioVideoEvent, ShowTypeId::AudioVideo)
LS_DECLARE_EVENT_CLASS(PowerEvent,       ShowTypeId::Power)
LS_DECLARE_EVENT_CLASS(LightEvent,       ShowTypeId::Light)
LS_DECLARE_EVENT_CLASS(SoundEvent,       ShowTypeId::Sound)
LS_DECLARE_EVENT_CLASS(LaserEvent,       ShowTypeId::Laser)
LS_DECLARE_EVENT_CLASS(MechanicalEvent,  ShowTypeId::Mechanical)
LS_DECLARE_EVENT_CLASS(WaterEvent,       ShowTypeId::Water)
LS_DECLARE_EVENT_CLASS(LedScreenEvent,   ShowTypeId::LedScreen)
LS_DECLARE_EVENT_CLASS(CustomEvent,      ShowTypeId::Custom)

#undef LS_DECLARE_EVENT_CLASS

} // namespace ls

#endif // LS_EVENT_H
