import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: root
    title: qsTr("运行日志")
    width: 720
    height: 460
    color: "#FFFFFF"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("日志"); font.bold: true }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("清空"); onClicked: function () { logModel.clear() } }
        }

        // 表头：时间 / 类型 / 内容
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text { text: qsTr("时间"); Layout.preferredWidth: 150; font.pixelSize: 11; color: "#8C8C8C" }
            Text { text: qsTr("类型"); Layout.preferredWidth: 48; font.pixelSize: 11; color: "#8C8C8C" }
            Text { text: qsTr("内容"); font.pixelSize: 11; color: "#8C8C8C" }
        }

        ListView {
            id: logView
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: logModel
            clip: true
            delegate: RowLayout {
                width: logView.width
                spacing: 8
                Text {
                    text: model.time
                    Layout.preferredWidth: 150
                    color: "#8C8C8C"
                    font.family: "Consolas"
                    font.pixelSize: 12
                }
                Text {
                    text: model.level
                    Layout.preferredWidth: 48
                    color: model.level === "错误" || model.level === "致命" ? "#C62828"
                          : model.level === "警告" ? "#EF6C00"
                          : model.level === "调试" ? "#9E9E9E" : "#1565C0"
                    font.pixelSize: 12
                }
                Text {
                    Layout.fillWidth: true
                    text: model.text
                    color: "#333333"
                    font.pixelSize: 12
                    wrapMode: Text.WrapAnywhere
                    padding: 1
                }
            }
        }
    }

    ListModel { id: logModel }

    function reload() {
        logModel.clear()
        const entries = vm.logEntries
        for (let i = 0; i < entries.length; ++i)
            logModel.append(entries[i])
    }

    Connections {
        target: vm
        function onLogChanged() { root.reload() }
    }
    Component.onCompleted: root.reload()
}
