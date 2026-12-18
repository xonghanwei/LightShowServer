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

    // 触发时间单独一行渲染，通用字段里去掉它（避免出现两个输入框）。
    function otherFields(fieldList) {
        const result = []
        for (let i = 0; i < fieldList.length; ++i) {
            if (fieldList[i].key !== "timeMs")
                result.push(fieldList[i])
        }
        return result
    }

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
    // allFields 是完整清单（含触发时间），fields 是交给通用字段组件渲染的那部分。
    property var allFields: []
    property var fields: propertyFields.fields
    property var fieldValues: propertyFields.values

    // 触发时间：输入的是时间轴时刻，右边同步显示换算出的毫秒码。
    property string timeText: ""
    property bool timeTextValid: true
    property double timeMsValue: 0

    // 输入的时刻合法性校验：格式不对就不换算，确定时也保持原时间不改
    // （否则事件时间被写成 0 或垃圾值，事件不会按预期触发）。
    function updateTimeText(text) {
        root.timeText = text
        const absolute = root.controller ? root.controller.parseTimeText(text) : -1
        if (absolute < 0) {
            root.timeTextValid = false
            root.timeMsValue = 0
            return
        }
        root.timeTextValid = true
        const start = root.showStartMs >= 0 ? root.showStartMs : 0
        root.timeMsValue = Math.max(0, absolute - start)
    }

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
        root.reloadFields()
        root.showWindow()
    }

    /** 按当前协议重新生成输入项：字段清单与取值都重新读一遍。 */
    function reloadFields() {
        const fieldList = root.controller ? root.controller.eventFields(root.queueId, root.eventId) : []
        const values = ({})
        for (let i = 0; i < fieldList.length; ++i) {
            const key = fieldList[i].key
            const value = root.controller
                ? root.controller.eventProperty(root.queueId, root.eventId, key) : ""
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
            ? root.controller.eventProperty(root.queueId, root.eventId, "enabled") === true : true
        root.triggerableValue = root.controller
            ? root.controller.eventProperty(root.queueId, root.eventId, "triggerable") === true : true
        root.allFields = fieldList
        // 先给取值再给字段：字段重建时输入框才能拿到初值。
        propertyFields.setValues(values)
        propertyFields.setFields(root.otherFields(fieldList))
        // 触发时间走专用行：输入时刻，右边显示毫秒码。
        root.updateTimeText(String(values["timeMs"]))
    }

    /**
     * 协议（方法）变了：立刻写回并按新协议的字段重画输入项。
     * 不重画的话，页面还停在旧协议的输入项上，改了协议等于没改。
     */
    function onFieldEdited(key, value) {
        if (key !== "protocol" || !root.controller || !root.editable)
            return
        root.controller.setEventProperties(root.queueId, root.eventId, ({ "protocol": value }))
        root.reloadFields()
    }

    // 确定：写回事件属性，队列面板里的事件卡片立刻刷新。
    function accept() {
        if (!root.controller || !root.editable)
            return
        const values = Object.assign({}, root.fieldValues)
        values["enabled"] = root.enabledValue
        values["triggerable"] = root.triggerableValue
        // 触发时间：时间轴时刻 → 相对演出起点的毫秒码。
        // 先把 timeMs 从待写值里去掉：输入框里是时刻文本，直接写回会被当成 0，
        // 事件时间被清零、事件不再触发。格式不合法时干脆不写，保持原时间不动。
        delete values["timeMs"]
        if (root.timeTextValid) {
            const relative = root.relativeMsFromTimeText(root.timeText)
            if (relative >= 0)
                values["timeMs"] = relative
        }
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
            // 事件 GUID：与「使能」同一行（只读标识）。
            Text {
                text: qsTr("事件 GUID")
                color: "#555555"
                font.pixelSize: 12
            }
            Text {
                objectName: "eventGuidText"
                Layout.fillWidth: true
                Layout.leftMargin: 6
                text: root.controller
                    ? String(root.controller.eventProperty(root.queueId, root.eventId, "id")) : ""
                color: "#8C8C8C"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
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
            // 事件类型：与「可触发」同一行（只读标识）。
            Text {
                text: qsTr("事件类型")
                color: "#555555"
                font.pixelSize: 12
            }
            Text {
                objectName: "eventTypeIdText"
                Layout.fillWidth: true
                Layout.leftMargin: 6
                text: root.controller
                    ? String(root.controller.eventProperty(root.queueId, root.eventId, "typeId")) : ""
                color: "#8C8C8C"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        // 触发时间：单独一行。左边输入时间轴时刻，右边同步显示换算出的毫秒码；
        // 时刻格式不合法时右边给出提示，确定时保持原时间不变。
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("触发时间")
                Layout.preferredWidth: 84
                Layout.minimumWidth: 84
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                color: "#555555"
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            TextField {
                id: timeField
                objectName: "eventField-timeMs"
                Layout.fillWidth: true
                enabled: root.editable
                font.pixelSize: 12
                implicitHeight: 22
                placeholderText: "HH:mm:ss"
                text: root.timeText
                onTextChanged: root.updateTimeText(text)
            }
            Text {
                objectName: "eventTimeMsText"
                Layout.minimumWidth: 132
                Layout.alignment: Qt.AlignVCenter
                color: root.timeTextValid ? "#8C8C8C" : "#C62828"
                font.pixelSize: 11
                text: root.timeTextValid
                    ? qsTr("转换毫秒: %1").arg(root.timeMsValue)
                    : qsTr("时刻格式不对")
                elide: Text.ElideRight
            }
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
            onFieldEdited: function (key, value) { root.onFieldEdited(key, value) }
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
