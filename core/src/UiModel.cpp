#include "lightshow/UiModel.h"

#include "lightshow/Common.h"

#include <QJsonArray>
#include <QJsonValue>

namespace ls {

QString uiShapeToString(UiShape shape)
{
    switch (shape) {
    case UiShape::Rectangle:   return QStringLiteral("rect");
    case UiShape::RoundedRect: return QStringLiteral("rounded");
    case UiShape::Ellipse:     return QStringLiteral("ellipse");
    case UiShape::Diamond:     return QStringLiteral("diamond");
    }
    return QStringLiteral("rounded");
}

UiShape uiShapeFromString(const QString &text, bool *ok)
{
    const QString value = text.trimmed().toLower();
    if (value == QStringLiteral("rect") || value == QStringLiteral("rectangle")) {
        if (ok) *ok = true;
        return UiShape::Rectangle;
    }
    if (value == QStringLiteral("ellipse") || value == QStringLiteral("circle")) {
        if (ok) *ok = true;
        return UiShape::Ellipse;
    }
    if (value == QStringLiteral("diamond")) {
        if (ok) *ok = true;
        return UiShape::Diamond;
    }
    if (value.isEmpty() || value == QStringLiteral("rounded")
        || value == QStringLiteral("roundedrect")) {
        if (ok) *ok = true;
        return UiShape::RoundedRect;
    }
    if (ok) *ok = false;
    return UiShape::RoundedRect;
}

QJsonObject UiVisualSpec::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("elementType"), elementType);
    obj.insert(QStringLiteral("typeId"), typeId);
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("color"), colorToString(color));
    obj.insert(QStringLiteral("background"), colorToString(background));
    obj.insert(QStringLiteral("borderColor"), colorToString(borderColor));
    obj.insert(QStringLiteral("textColor"), colorToString(textColor));
    obj.insert(QStringLiteral("widthPx"), sizePx.width());
    obj.insert(QStringLiteral("heightPx"), sizePx.height());
    obj.insert(QStringLiteral("xPx"), positionPx.x());
    obj.insert(QStringLiteral("yPx"), positionPx.y());
    obj.insert(QStringLiteral("borderWidthPx"), borderWidthPx);
    obj.insert(QStringLiteral("radiusPx"), radiusPx);
    obj.insert(QStringLiteral("fontSize"), fontSize);
    obj.insert(QStringLiteral("opacity"), opacity);
    obj.insert(QStringLiteral("zOrder"), zOrder);
    obj.insert(QStringLiteral("visible"), visible);
    obj.insert(QStringLiteral("shape"), uiShapeToString(shape));
    obj.insert(QStringLiteral("icon"), icon);
    obj.insert(QStringLiteral("toolTip"), toolTip);
    obj.insert(QStringLiteral("custom"), QJsonObject::fromVariantMap(custom));
    return obj;
}

UiVisualSpec UiVisualSpec::fromJson(const QJsonObject &obj)
{
    UiVisualSpec spec;
    if (obj.isEmpty())
        return spec;

    spec.elementType = obj.value(QStringLiteral("elementType")).toString();
    spec.typeId = obj.value(QStringLiteral("typeId")).toString();
    spec.id = obj.value(QStringLiteral("id")).toString();
    spec.name = obj.value(QStringLiteral("name")).toString();
    spec.color = colorFromString(obj.value(QStringLiteral("color")).toString(), spec.color);
    spec.background = colorFromString(obj.value(QStringLiteral("background")).toString(), spec.background);
    spec.borderColor = colorFromString(obj.value(QStringLiteral("borderColor")).toString(), spec.borderColor);
    spec.textColor = colorFromString(obj.value(QStringLiteral("textColor")).toString(), spec.textColor);
    spec.sizePx = QSizeF(
        qBound(1.0, obj.value(QStringLiteral("widthPx")).toDouble(spec.sizePx.width()), 100000.0),
        qBound(1.0, obj.value(QStringLiteral("heightPx")).toDouble(spec.sizePx.height()), 100000.0));
    spec.positionPx = QPointF(
        qBound(-1000000.0, obj.value(QStringLiteral("xPx")).toDouble(spec.positionPx.x()), 1000000.0),
        qBound(-1000000.0, obj.value(QStringLiteral("yPx")).toDouble(spec.positionPx.y()), 1000000.0));
    spec.borderWidthPx = qBound(0, obj.value(QStringLiteral("borderWidthPx")).toInt(spec.borderWidthPx), 64);
    spec.radiusPx = qBound(0, obj.value(QStringLiteral("radiusPx")).toInt(spec.radiusPx), 256);
    spec.fontSize = qBound(6, obj.value(QStringLiteral("fontSize")).toInt(spec.fontSize), 72);
    spec.opacity = qBound(0.0, obj.value(QStringLiteral("opacity")).toDouble(spec.opacity), 1.0);
    spec.zOrder = qBound(-1000, obj.value(QStringLiteral("zOrder")).toInt(spec.zOrder), 1000);
    spec.visible = obj.value(QStringLiteral("visible")).toBool(spec.visible);
    spec.shape = uiShapeFromString(obj.value(QStringLiteral("shape")).toString(), nullptr);
    spec.icon = obj.value(QStringLiteral("icon")).toString();
    spec.toolTip = obj.value(QStringLiteral("toolTip")).toString();
    spec.custom = obj.value(QStringLiteral("custom")).toObject().toVariantMap();
    return spec;
}

bool UiVisualSpec::operator==(const UiVisualSpec &other) const
{
    return elementType == other.elementType
        && typeId == other.typeId
        && id == other.id
        && name == other.name
        && color == other.color
        && background == other.background
        && borderColor == other.borderColor
        && textColor == other.textColor
        && sizePx == other.sizePx
        && positionPx == other.positionPx
        && borderWidthPx == other.borderWidthPx
        && radiusPx == other.radiusPx
        && fontSize == other.fontSize
        && qFuzzyCompare(opacity, other.opacity)
        && zOrder == other.zOrder
        && visible == other.visible
        && shape == other.shape
        && icon == other.icon
        && toolTip == other.toolTip
        && custom == other.custom;
}

UiVisualSpec defaultEventUi(const QString &typeId)
{
    UiVisualSpec spec;
    spec.elementType = QStringLiteral("event");
    spec.typeId = typeId;
    spec.name = showTypeDisplayName(showTypeIdFromString(typeId));
    spec.color = defaultColorFor(showTypeIdFromString(typeId));
    spec.sizePx = QSizeF(120.0, 40.0);
    spec.fontSize = 11;
    spec.shape = UiShape::RoundedRect;
    return spec;
}

UiVisualSpec defaultQueueUi(const QString &typeId)
{
    UiVisualSpec spec;
    spec.elementType = QStringLiteral("queue");
    spec.typeId = typeId;
    spec.name = showTypeDisplayName(showTypeIdFromString(typeId));
    spec.color = defaultColorFor(showTypeIdFromString(typeId));
    // 队列轨道默认宽度（像素）：与时间轴同一像素比例，UI 层按此宽度绘制事件轨道。
    spec.sizePx = QSizeF(1200.0, 56.0);
    spec.fontSize = 13;
    spec.shape = UiShape::Rectangle;
    return spec;
}

QStringList uiPropertyFields()
{
    return { QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("color"),
             QStringLiteral("background"), QStringLiteral("borderColor"), QStringLiteral("textColor"),
             QStringLiteral("widthPx"), QStringLiteral("heightPx"), QStringLiteral("xPx"),
             QStringLiteral("yPx"), QStringLiteral("borderWidthPx"), QStringLiteral("radiusPx"),
             QStringLiteral("fontSize"), QStringLiteral("opacity"), QStringLiteral("zOrder"),
             QStringLiteral("visible"), QStringLiteral("shape"), QStringLiteral("icon"),
             QStringLiteral("toolTip") };
}

} // namespace ls
