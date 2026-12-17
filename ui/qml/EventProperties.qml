import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    property var controller: null
    property string queueId: ""
    property string eventId: ""
    property string typeId: ""
    property var fields: []
    property var fieldValues: ({})

    // 演出运行中禁止一切事件属性修改。
    readonly property bool editable: root.controller && !root.controller.running

    title: qsTr("事件属性 - ") + eventId
    standardButtons: root.editable ? (Dialog.Ok | Dialog.Cancel) : Dialog.Cancel
    width: 420
    height: Math.min(594, 154 + fields.length * 34)

    function showFor(qid, eid, tid) {
        root.queueId = qid
        root.eventId = eid
        root.typeId = tid
        root.fields = root.controller ? root.controller.eventFields(tid) : []
        const values = ({})
        for (let i = 0; i < root.fields.length; ++i) {
            const key = root.fields[i]
            const value = root.controller.eventProperty(qid, eid, key)
            values[key] = value === undefined || value === null ? "" : value
        }
        values["enabled"] = root.controller
            ? root.controller.eventProperty(qid, eid, "enabled")
            : true
        values["triggerable"] = root.controller
            ? root.controller.eventProperty(qid, eid, "triggerable")
            : true
        root.fieldValues = values
        root.open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        // 使能勾选项（未使能的事件不触发）
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("使能")
                width: 130
                color: "#444444"
            }
            CheckBox {
                objectName: "eventEnabledCheck"
                enabled: root.editable
                checked: root.fieldValues["enabled"] === undefined
                         ? true
                         : root.fieldValues["enabled"] === true
                onToggled: function () {
                    const values = root.fieldValues
                    values["enabled"] = checked
                    root.fieldValues = values
                }
            }
            Item { Layout.fillWidth: true }
        }

        // 可触发勾选项：与使能独立，关闭时事件卡片灰显且不会触发。
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("可触发")
                width: 130
                color: "#444444"
            }
            CheckBox {
                objectName: "eventTriggerableCheck"
                enabled: root.editable
                checked: root.fieldValues["triggerable"] === undefined
                         ? true
                         : root.fieldValues["triggerable"] === true
                onToggled: function () {
                    const values = root.fieldValues
                    values["triggerable"] = checked
                    root.fieldValues = values
                }
            }
            Item { Layout.fillWidth: true }
        }

        Repeater {
            objectName: "fieldsRepeater"
            model: root.fields
            delegate: RowLayout {
                Layout.fillWidth: true
                Text {
                    text: modelData
                    width: 130
                    color: "#444444"
                }
                TextField {
                    objectName: "field-" + modelData
                    Layout.fillWidth: true
                    enabled: root.editable
                    text: root.fieldValues[modelData] !== undefined ? String(root.fieldValues[modelData]) : ""
                    onTextChanged: function () {
                        const values = root.fieldValues
                        values[modelData] = text
                        root.fieldValues = values
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                objectName: "eventDeleteButton"
                text: qsTr("删除事件")
                enabled: root.editable
                onClicked: function () {
                    if (root.controller)
                        root.controller.removeEvent(root.queueId, root.eventId)
                    root.close()
                }
            }
        }
    }

    onAccepted: function () {
        if (root.controller && root.editable)
            root.controller.setEventProperties(root.queueId, root.eventId, root.fieldValues)
    }
}
