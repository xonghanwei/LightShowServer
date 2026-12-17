import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 新建项目窗口（独立子窗口）：
 * 项目名称、保存位置（目录 + 文件名）与项目属性一次填写，
 * 确定后直接创建项目、应用属性并保存到指定位置。
 */
Window {
    id: root
    objectName: "newProjectWindow"
    property var controller: null
    property var folderDialog: null        // FolderDialog：用于挑选保存目录
    /** 主窗口所在位置：子窗口按它居中，多显示器下不会跑到别的屏。 */
    property rect hostGeometry: Qt.rect(0, 0, 0, 0)
    property string directory: ""
    property string fileName: ""
    property string statusText: ""

    // 属性取值来自共享的字段组件。
    property var values: propertyFields.values

    title: qsTr("新建项目")
    width: 540
    height: Math.min(600, 240 + propertyFields.fields.length * 36)
    minimumWidth: 480
    minimumHeight: 420

    // 居中显示：按窗口实际所在屏幕定位（多显示器环境下不会跑到副屏）。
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

    function openForNew() {
        root.directory = root.controller ? root.controller.defaultProjectDirectory() : ""
        root.fileName = "project.json"
        root.statusText = ""
        // 新建项目的属性取 schema 默认值，而不是当前项目的取值。
        propertyFields.setValues(root.controller ? root.controller.defaultProjectProperties() : ({}))
        propertyFields.setFields(root.controller ? root.controller.projectFields : [])
        if (root.folderDialog)
            root.folderDialog.currentFolder = root.controller.localFileUrl(root.directory)
        root.show()
        root.centerOnScreen()
        root.raise()
        root.requestActivate()
    }

    // 确定：创建项目 → 应用属性 → 保存到指定位置。
    function accept() {
        if (!root.controller)
            return
        const name = root.values["name"] !== undefined ? String(root.values["name"]).trim() : ""
        if (name === "") {
            root.statusText = qsTr("请填写项目名称")
            return
        }
        if (root.directory === "") {
            root.statusText = qsTr("请选择保存目录")
            return
        }
        const fileName = root.fileName.trim()
        if (fileName === "") {
            root.statusText = qsTr("请填写文件名")
            return
        }
        if (!root.controller.newProject(name)) {
            root.statusText = root.controller.lastError
            return
        }
        root.controller.setProjectProperties(root.values)
        // 路径拼接、.json 后缀与写盘都由后端完成。
        if (!root.controller.saveProjectInDirectory(root.directory, fileName)) {
            root.statusText = root.controller.lastError
            return
        }
        root.close()
    }

    Component.onCompleted: {
        const screen = Screen.primaryScreen
        if (screen) {
            const area = screen.availableGeometry
            root.x = area.x + Math.max(0, (area.width - root.width) / 2)
            root.y = area.y + Math.max(0, (area.height - root.height) / 2)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        Text {
            text: qsTr("新建的项目按下列属性初始化，确认后立即创建并保存。")
            color: "#8C8C8C"
            font.pixelSize: 11
        }

        // 保存位置：目录 + 文件名
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Text {
                text: qsTr("保存到")
                color: "#555555"
                font.pixelSize: 11
                Layout.preferredWidth: 46
            }
            TextField {
                id: directoryField
                objectName: "newProjectDirectoryField"
                Layout.fillWidth: true
                font.pixelSize: 11
                text: root.directory
                placeholderText: qsTr("选择或输入保存目录")
                onTextChanged: function () {
                    if (text !== root.directory)
                        root.directory = text
                }
            }
            Button {
                objectName: "newProjectBrowseButton"
                text: qsTr("浏览…")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: function () {
                    if (root.folderDialog) {
                        root.folderDialog.currentFolder = root.controller.localFileUrl(root.directory)
                        root.folderDialog.open()
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Text {
                text: qsTr("文件名")
                color: "#555555"
                font.pixelSize: 11
                Layout.preferredWidth: 46
            }
            TextField {
                objectName: "newProjectFileNameField"
                Layout.fillWidth: true
                font.pixelSize: 11
                text: root.fileName
                placeholderText: qsTr("project.json")
                onTextChanged: function () { root.fileName = text }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#FFFFFF"
            border.color: "#E0E0E0"
            radius: 4

            ProjectPropertyFields {
                id: propertyFields
                objectName: "newProjectPropertyFields"
                anchors.fill: parent
                anchors.margins: 10
                controller: root.controller
                repeaterName: "newProjectFieldsRepeater"
                fieldPrefix: "newProjectField-"
                choicePrefix: "newProjectFieldChoice-"
            }
        }

        // 底部：提示与按钮
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Text {
                Layout.fillWidth: true
                text: root.statusText
                color: "#C62828"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Button {
                objectName: "newProjectCancelButton"
                text: qsTr("取消")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.close()
            }
            Button {
                objectName: "newProjectOkButton"
                text: qsTr("创建")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.accept()
            }
        }
    }
}
