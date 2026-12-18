import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "projectCard"
    property var controller: null
    property var gatewayConfigDialog: null
    property var propertiesWindow: null
    /** 主窗口所在位置：弹出的子窗口按它居中。 */
    property rect hostGeometry: Qt.rect(0, 0, 0, 0)
    property real headerHeight: 22
    property real rowHeight: 16
    property real splitterSize: 4
    property real minCardHeight: 44
    // 属性字段按 schema 生成；所有属性集中在同一行，不再分行显示。
    property var fields: root.controller ? root.controller.projectFields : []
    // 列数 = 字段数 + 1（网关一格）：所有内容挤在一行里，卡片最紧凑。
    property int propertyColumns: Math.max(1, fields.length) + 1
    property int propertyRowCount: Math.ceil((Math.max(1, fields.length) + 1) / propertyColumns)
    property real cardHeight: Math.max(minCardHeight,
                                       headerHeight + propertyRowCount * rowHeight + 8 + splitterSize)
    Layout.preferredHeight: cardHeight
    Layout.minimumHeight: minCardHeight
    implicitHeight: cardHeight
    radius: 4
    color: root.controller && root.controller.projectInfo.ui
           ? root.controller.projectInfo.ui.background : "#FFFFFF"
    border.color: root.controller && root.controller.projectInfo.ui
                  ? root.controller.projectInfo.ui.borderColor : "#E0E0E0"

    function info() {
        return root.controller ? root.controller.projectInfo : ({})
    }

    // 属性显示：按当前项目的属性 schema 取值并格式化。
    // 新建/编辑项目的属性页用的是同一份字段（controller.projectFields）。
    function propertyDisplay(field) {
        if (!root.controller)
            return ""
        // 读取 projectInfo 建立绑定依赖：projectProperty() 是方法调用，本身不产生依赖，
        // 属性改动后靠 projectInfoChanged 触发这里重新求值。
        const info = root.controller.projectInfo
        if (!info)
            return ""
        const value = root.controller.projectProperty(field.key)
        if (value === undefined || value === null || value === "")
            return field.key === "name" ? qsTr("未命名") : qsTr("未设置")
        const text = String(value)
        if (field.type === "check")
            return text === "true" ? qsTr("是") : qsTr("否")
        if (field.type === "choice") {
            const options = field.options || []
            for (let i = 0; i < options.length; ++i) {
                if (options[i].value === text)
                    return options[i].label
            }
        }
        return text
    }

    // 标题栏
    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.headerHeight
        color: "#F7F7F7"
        radius: 4
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#E0E0E0"
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 4
            Text { text: qsTr("项目"); font.bold: true; color: "#222222"; font.pixelSize: 11 }
            Item { Layout.fillWidth: true }
            // 项目属性页：按当前项目的属性生成，新建与编辑共用。
            Button {
                id: propertiesButton
                objectName: "projectPropertiesButton"
                text: qsTr("属性")
                implicitWidth: 44
                implicitHeight: 18
                padding: 0
                font.pixelSize: 10
                // 没有项目时按钮置灰；演出运行中禁止修改项目属性。
                enabled: root.controller && root.controller.hasProject
                         && !root.controller.running
                onClicked: function () {
                    if (root.propertiesWindow)
                        root.propertiesWindow.openForEdit()
                }
            }
            // 演出控制：开始表演 / 结束表演
            Button {
                id: startShowButton
                objectName: "startShowButton"
                text: qsTr("开始表演")
                implicitWidth: 56
                implicitHeight: 18
                padding: 0
                font.pixelSize: 10
                enabled: root.controller && root.controller.hasProject
                         && !root.controller.running
                onClicked: function () {
                    if (root.controller)
                        root.controller.start()
                }
            }
            Button {
                id: stopShowButton
                objectName: "stopShowButton"
                text: qsTr("结束表演")
                implicitWidth: 56
                implicitHeight: 18
                padding: 0
                font.pixelSize: 10
                enabled: root.controller && root.controller.hasProject
                         && root.controller.running
                onClicked: function () {
                    if (root.controller)
                        root.controller.stop()
                }
            }
            Text {
                text: root.controller ? root.controller.status : ""
                color: "#1565C0"
                font.bold: true
                font.pixelSize: 10
            }
        }
    }

    // 属性区：字段按当前项目的属性 schema 生成，UI 接口属性不进入这里。
    GridLayout {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: heightSplitter.top
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 2
        anchors.bottomMargin: 2
        columns: root.propertyColumns
        columnSpacing: 4
        rowSpacing: 1

        Repeater {
            objectName: "projectPropertiesRepeater"
            model: root.fields
            delegate: RowLayout {
                Layout.columnSpan: 1
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: modelData.label
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    // 标签宽度跟着文字走（上限 64），短标签不占空位，长标签不被截断。
                    Layout.maximumWidth: 64
                    elide: Text.ElideRight
                }
                Text {
                    objectName: "projectProperty-" + modelData.key
                    text: root.propertyDisplay(modelData)
                    color: "#222222"
                    font.pixelSize: 11
                    font.bold: modelData.key === "name"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        // 网关配置：网关是集合，不属于单个属性字段，但与属性同处一行。
        RowLayout {
            Layout.columnSpan: 1
            Layout.fillWidth: true
            spacing: 4
            Text {
                text: qsTr("网关")
                color: "#8C8C8C"
                font.pixelSize: 10
            }
            // 齿轮按钮：打开网关配置子窗口（图标自绘，避免字体缺字与原生样式限制）
            Item {
                objectName: "gatewayConfigButton"
                Layout.preferredWidth: 18
                Layout.preferredHeight: 16
                width: 18
                height: 16
                // 没有项目时网关配置也不可用；演出运行中禁止改网关。
                enabled: root.controller && root.controller.hasProject
                         && !root.controller.running
                opacity: enabled ? 1.0 : 0.35

                Canvas {
                    id: gearIcon
                    anchors.centerIn: parent
                    width: 12
                    height: 12
                    opacity: root.controller && root.controller.hasProject ? 1.0 : 0.35
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const cx = width / 2
                        const cy = height / 2
                        const teeth = 8
                        ctx.beginPath()
                        for (let i = 0; i < teeth * 2; ++i) {
                            const r = (i % 2 === 0) ? width * 0.5 : width * 0.34
                            const a = Math.PI * i / teeth - Math.PI / 2
                            const x = cx + Math.cos(a) * r
                            const y = cy + Math.sin(a) * r
                            if (i === 0)
                                ctx.moveTo(x, y)
                            else
                                ctx.lineTo(x, y)
                        }
                        ctx.closePath()
                        ctx.fillStyle = "#1565C0"
                        ctx.fill()
                        // 中心孔
                        ctx.globalCompositeOperation = "destination-out"
                        ctx.beginPath()
                        ctx.arc(cx, cy, width * 0.18, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.globalCompositeOperation = "source-over"
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function () {
                        if (root.gatewayConfigDialog) {
                            root.gatewayConfigDialog.hostGeometry = root.hostGeometry
                            root.gatewayConfigDialog.openDialog()
                        }
                    }
                }
            }
            Repeater {
                model: root.controller ? root.controller.projectInfo.gateways : []
                delegate: Rectangle {
                    height: 16
                    width: gatewayLabel.implicitWidth + 12
                    color: "#EAF2FB"
                    border.color: "#1565C0"
                    radius: 3
                    Text {
                        id: gatewayLabel
                        anchors.centerIn: parent
                        // 只显示概要，连接参数在网关配置窗口里查看。
                        text: modelData.name + " · " + modelData.protocol
                              + (modelData.enabled ? "" : " · " + qsTr("已禁用"))
                        color: "#0D47A1"
                        font.pixelSize: 9
                    }
                }
            }
            Text {
                text: qsTr("暂无网关")
                visible: !root.controller || root.controller.projectInfo.gateways.length === 0
                color: "#8C8C8C"
                font.pixelSize: 10
            }
        }
    }

    // 底部高度分割条：向上拖动增加项目卡片高度，最小 minCardHeight。
    Rectangle {
        id: heightSplitter
        objectName: "projectHeightSplitter"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.splitterSize
        color: "#F0F0F0"
        border.color: "#D0D0D0"
        z: 3

        Rectangle {
            width: 40
            height: 2
            anchors.centerIn: parent
            color: "#9E9E9E"
            radius: 1
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SplitVCursor
            property real startSceneY: 0
            property real startHeight: 0
            onPressed: function (mouse) {
                startSceneY = heightSplitter.mapToGlobal(Qt.point(mouse.x, mouse.y)).y
                startHeight = root.cardHeight
            }
            onPositionChanged: function (mouse) {
                if (!pressed)
                    return
                const sceneY = heightSplitter.mapToGlobal(Qt.point(mouse.x, mouse.y)).y
                root.cardHeight = Math.max(root.minCardHeight,
                                           startHeight + startSceneY - sceneY)
            }
        }
    }
}
