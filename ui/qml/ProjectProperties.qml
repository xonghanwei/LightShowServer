import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 项目属性页（独立子窗口）：新建项目与编辑项目共用。
 * 字段完全按当前项目的属性 schema 生成（controller.projectFields），
 * 不为每个属性单独构建 UI 接口属性；字段渲染由 PropertyFields 承担。
 * 作为独立窗口打开，可单独拖动与切换，确定后项目卡片立刻刷新。
 */
Window {
    id: root
    objectName: "projectPropertiesWindow"
    property var controller: null
    property string mode: "edit"        // new / edit
    /** 主窗口所在位置：子窗口按它居中，多显示器下不会跑到别的屏。 */
    property rect hostGeometry: Qt.rect(0, 0, 0, 0)
    // 演出运行中禁止修改项目属性。
    readonly property bool editable: root.controller && !root.controller.running

    // 字段清单与取值都来自共享的字段组件，这里只做只读别名。
    property var fields: propertyFields.fields
    property var fieldValues: propertyFields.values

    title: root.mode === "new" ? qsTr("新建项目属性") : qsTr("项目属性")
    width: 440
    height: Math.min(440, 92 + fields.length * 32)
    minimumWidth: 380
    minimumHeight: 240

    function setValue(key, value) {
        propertyFields.setValue(key, value)
    }

    // 从当前项目读取属性值，按 schema 生成的字段逐项填入。
    function loadValues() {
        const fieldList = root.controller ? root.controller.projectFields : []
        const values = ({})
        for (let i = 0; i < fieldList.length; ++i) {
            const key = fieldList[i].key
            const value = root.controller ? root.controller.projectProperty(key) : ""
            values[key] = value === undefined || value === null ? "" : String(value)
        }
        // 先给取值再给字段：字段重建时输入框才能拿到初值。
        propertyFields.setValues(values)
        propertyFields.setFields(fieldList)
    }

    // 打开时居中显示：按窗口实际所在屏幕定位（多显示器环境下不会跑到副屏）。
    function centerOnScreen() {
        // 主窗口几何优先：多显示器下按主窗口位置居中最贴近用户视线。
        if (root.hostGeometry.width > 0) {
            root.x = Math.round(root.hostGeometry.x
                               + (root.hostGeometry.width - root.width) / 2)
            root.y = Math.round(root.hostGeometry.y
                               + (root.hostGeometry.height - root.height) / 2)
            return
        }
        const screen = root.screen ? root.screen : Screen.primaryScreen
        if (!screen)
            return
        const area = screen.availableGeometry
        if (!area)
            return
        root.x = area.x + Math.max(0, (area.width - root.width) / 2)
        root.y = area.y + Math.max(0, (area.height - root.height) / 2)
    }

    function showWindow() {
        root.show()
        root.centerOnScreen()
        root.raise()
        root.requestActivate()
    }

    function openForNew() {
        root.mode = "new"
        root.loadValues()
        root.showWindow()
    }

    function openForEdit() {
        root.mode = "edit"
        root.loadValues()
        root.showWindow()
    }

    // 确定：写回项目，卡片上的属性行立刻刷新。
    function accept() {
        if (!root.controller || !root.editable)
            return
        root.controller.setProjectProperties(root.fieldValues)
        root.close()
    }

    function reject() {
        root.close()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        Text {
            text: root.mode === "new" ? qsTr("新建的项目按下列属性初始化，可随时修改。")
                                    : qsTr("按当前项目的属性修改，确定后项目卡片立刻更新。")
            color: "#8C8C8C"
            font.pixelSize: 11
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#E8E8E8"
        }

        PropertyFields {
            id: propertyFields
            objectName: "projectPropertyFields"
            labelWidth: 92
            Layout.fillWidth: true
            Layout.fillHeight: true
            controller: root.controller
            editable: root.editable
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#E8E8E8"
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Item { Layout.fillWidth: true }
            Button {
                objectName: "projectPropertiesCancelButton"
                text: qsTr("取消")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.reject()
            }
            Button {
                objectName: "projectPropertiesOkButton"
                text: qsTr("确定")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable
                onClicked: root.accept()
            }
        }
    }

    // 打开前先按当前项目填好字段，界面一出现就能看到属性值。
    Component.onCompleted: root.loadValues()
}
