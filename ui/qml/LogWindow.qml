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

        ListView {
            id: logView
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: logModel
            clip: true
            delegate: Text {
                width: logView.width
                text: line
                color: "#333333"
                font.family: "Consolas"
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
                padding: 2
            }
        }
    }

    ListModel { id: logModel }

    Connections {
        target: vm
        function onLogChanged() {
            logModel.clear()
            const lines = vm.logLines
            for (let i = 0; i < lines.length; ++i)
                logModel.append({ "line": lines[i] })
        }
    }
    Component.onCompleted: {
        const lines = vm.logLines
        for (let i = 0; i < lines.length; ++i)
            logModel.append({ "line": lines[i] })
    }
}
