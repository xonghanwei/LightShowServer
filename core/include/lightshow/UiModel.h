#ifndef LS_UIMODEL_H
#define LS_UIMODEL_H

#include <QColor>
#include <QJsonObject>
#include <QMetaType>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVariantMap>

namespace ls {

/** 元素形状：仅作为绘制提示，UI/Web 可按需扩展。 */
enum class UiShape { Rectangle, RoundedRect, Ellipse, Diamond };
QString uiShapeToString(UiShape shape);
UiShape uiShapeFromString(const QString &text, bool *ok = nullptr);

/**
 * 事件/队列共用的可视属性描述。
 * 该结构不依赖 QWidget/QML/Web，后期 UI 可直接按它绘制，或把它交给插件工厂创建元素。
 */
struct UiVisualSpec {
    QString elementType;                       // event / queue / 插件自定义类型
    QString typeId;                            // 元素类型 id（插件自定义类型可为空）
    QString id;                                // 实例 id，与领域对象 id 对应
    QString name;                              // 显示名称
    QColor color = QColor("#4A90E2");          // 主色/前景色
    QColor background = QColor("#FFFFFF");     // 背景色
    QColor borderColor = QColor("#9E9E9E");    // 边框色
    QColor textColor = QColor("#222222");      // 文字色
    QSizeF sizePx = QSizeF(120.0, 40.0);       // 元素大小（像素）
    QPointF positionPx = QPointF(0.0, 0.0);    // 元素位置（像素）
    int borderWidthPx = 1;
    int radiusPx = 4;
    int fontSize = 12;
    double opacity = 1.0;
    int zOrder = 0;
    bool visible = true;
    UiShape shape = UiShape::RoundedRect;
    QString icon;
    QString toolTip;
    QVariantMap custom;                        // 插件自定义绘制参数

    QJsonObject toJson() const;
    static UiVisualSpec fromJson(const QJsonObject &obj);

    bool operator==(const UiVisualSpec &other) const;
    bool operator!=(const UiVisualSpec &other) const { return !(*this == other); }
};

/** 事件与队列共用的 UI 接口：UI/Web 通过它读取或写入绘制属性。 */
class IUiElement {
public:
    virtual ~IUiElement() = default;

    virtual UiVisualSpec uiSpec() const = 0;
    virtual void setUiSpec(const UiVisualSpec &spec) = 0;

    /** 只读快照：不暴露领域对象指针，供 UI/Web 绑定或直接绘制。 */
    virtual UiVisualSpec uiSnapshot() const = 0;
};

/** 内置类型的默认可视属性；插件可返回自己的默认值。 */
UiVisualSpec defaultEventUi(const QString &typeId);
UiVisualSpec defaultQueueUi(const QString &typeId);

/** 属性页 schema 中的 UI 字段清单，供后期 UI 动态生成属性编辑器。 */
QStringList uiPropertyFields();

} // namespace ls

Q_DECLARE_METATYPE(ls::UiVisualSpec)

#endif // LS_UIMODEL_H
