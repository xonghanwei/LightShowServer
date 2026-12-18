import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 事件属性页（独立子窗口）：与项目属性页同一模式——
 * 独立的 Window（有自己的标题栏，可单独拖动与切换），字段按事件类型的属性 schema 生成，
 * 不构建 UI 接口属性（背景色、边框、字号等由元素自身的可视属性维护）。
 * 打开事件卡片上的齿轮即弹出本页，确定后事件卡片立刻刷新。
 */
Window {
    id: root
    objectName: "eventPropertiesWindow"
    property var controller: null
    property string queueId: ""
    property string eventId: ""
    property string typeId: ""
    /** 主窗口所在位置：子窗口按它居中，多显示器下不会跑到别的屏。 */
    property rect hostGeometry: Qt.rect(0, 0, 0, 0)
    // 演出运行中禁止一切事件属性修改。
    readonly property bool editable: root.controller && !root.controller.running

    // 使能与可触发是两个开关，独立于属性字段，单独保存。
    property bool enabledValue: true
    property bool triggerableValue: true
    /** 表演开始时间（绝对时刻）：触发时间在时间轴上的位置。 */
    property double showStartMs: root.controller ? root.controller.showStartMs : 0
    /** 表演结束时间（绝对时刻）。 */
    property double showEndMs: root.controller ? root.controller.showEndMs : -1
    /** 项目属性「事件限制在表演时间内」：开启后触发时间必须落在表演区间内。 */
    readonly property bool constrainEventsToShowWindow:
        // 直接读项目信息里的标志：属性改动会触发 projectInfoChanged，绑定随之刷新。
        root.controller && root.controller.projectInfo
        ? root.controller.projectInfo.constrainEventsToShowWindow === "true" : false

    // 触发时间用时间轴上的时刻显示（与事件卡片一致）：内部存的是相对演出起点的毫秒码。
    function absoluteTimeText(relativeMs) {
        if (!root.controller)
            return ""
        return root.controller.formatTime(relativeMs + root.showStartMs).replace(/\.\d{3}/, "")
    }

    // 时间轴时刻换算回相对演出起点的毫秒码；解析不了返回 -1（保持原值不改）。
    function relativeMsFromTimeText(text) {
        if (!root.controller)
            return -1
        const absolute = root.controller.parseTimeText(text)
        if (absolute < 0)
            return -1
        // 开了「事件限制在表演时间内」就把时刻夹回表演区间。
        let bounded = absolute
        if (root.constrainEventsToShowWindow
                && root.showStartMs >= 0 && root.showEndMs > root.showStartMs)
            bounded = Math.max(root.showStartMs, Math.min(root.showEndMs, absolute))
        // 允许早于表演开始时刻：相对码可以为负。
        return bounded - root.showStartMs
    }

    // 字段清单与取值都来自共享的字段组件，这里只做只读别名。
    property var fields: propertyFields.fields
    property var fieldValues: propertyFields.values

    title: qsTr("事件属性")
    width: 440
    height: Math.min(520, 150 + fields.length * 32)
    minimumWidth: 380
    minimumHeight: 260

    // 打开时居中显示：按主窗口位置定位（多显示器环境下不会跑到副屏）。
    function centerOnScreen() {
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

    // 打开指定事件的属性页：字段按 schema 生成，取值按字段逐项读回。
    function showFor(qid, eid, tid) {
        root.queueId = qid
        root.eventId = eid
        root.typeId = tid
        const fieldList = root.controller ? root.controller.eventFields(qid, eid) : []
        const values = ({})
        for (let i = 0; i < fieldList.length; ++i) {
            const key = fieldList[i].key
            const value = root.controller
                ? root.controller.eventProperty(qid, eid, key) : ""
            if (value === undefined || value === null) {
                values[key] = ""
                continue
            }
            // 触发时间显示时间轴上的时刻（与事件卡片上的显示一致）。
            values[key] = key === "timeMs"
                ? root.absoluteTimeText(Number(value))
                : String(value)
        }
        root.enabledValue = root.controller
            ? root.controller.eventProperty(qid, eid, "enabled") === true : true
        root.triggerableValue = root.controller
            ? root.controller.eventProperty(qid, eid, "triggerable") === true : true
        // 先给取值再给字段：字段重建时输入框才能拿到初值。
        propertyFields.setValues(values)
        propertyFields.setFields(fieldList)
        root.showWindow()
    }

    // 确定：写回事件属性，队列面板里的事件卡片立刻刷新。
    function accept() {
        if (!root.controller || !root.editable)
            return
        const values = Object.assign({}, root.fieldValues)
        values["enabled"] = root.enabledValue
        values["triggerable"] = root.triggerableValue
        // 触发时间：时间轴时刻 → 相对演出起点的毫秒码（解析不了就保持原值）。
        const relative = root.relativeMsFromTimeText(String(values["timeMs"]))
        if (relative >= 0)
            values["timeMs"] = relative
        root.controller.setEventProperties(root.queueId, root.eventId, values)
        root.close()
    }

    function reject() {
        root.close()
    }

    // 删除事件：先落库再关闭窗口。
    function removeEvent() {
        if (!root.controller || !root.editable)
            return
        root.controller.removeEvent(root.queueId, root.eventId)
        root.close()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        Text {
            text: qsTr("按事件类型的属性修改，确定后事件卡片立刻更新。")
            color: "#8C8C8C"
            font.pixelSize: 11
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#E8E8E8"
        }

        // 使能与可触发：两个开关独立于属性字段。
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("使能")
                Layout.preferredWidth: 84
                Layout.minimumWidth: 84
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                color: "#555555"
                font.pixelSize: 12
            }
            CheckBox {
                objectName: "eventEnabledCheck"
                enabled: root.editable
                checked: root.enabledValue
                onToggled: root.enabledValue = checked
            }
            Item { Layout.fillWidth: true }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("可触发")
                Layout.preferredWidth: 84
                Layout.minimumWidth: 84
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                color: "#555555"
                font.pixelSize: 12
            }
            CheckBox {
                objectName: "eventTriggerableCheck"
                enabled: root.editable
                checked: root.triggerableValue
                onToggled: root.triggerableValue = checked
            }
            Item { Layout.fillWidth: true }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#E8E8E8"
        }

        PropertyFields {
            id: propertyFields
            objectName: "eventPropertyFields"
            repeaterName: "eventFieldsRepeater"
            fieldPrefix: "eventField-"
            choicePrefix: "eventFieldChoice-"
            readonlyPrefix: "eventFieldReadonly-"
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
            Button {
                objectName: "eventDeleteButton"
                text: qsTr("删除事件")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable
                onClicked: root.removeEvent()
            }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "eventPropertiesCancelButton"
                text: qsTr("取消")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.reject()
            }
            Button {
                objectName: "eventPropertiesOkButton"
                text: qsTr("确定")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable
                onClicked: root.accept()
            }
        }
    }
}
