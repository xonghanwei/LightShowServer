import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 队列属性设置子窗口：上半部分设置队列自身的属性（名称、类型、颜色、使能、轨道宽度），
 * 下半部分用列表展示该队列当前的所有事件信息（双击事件可打开事件属性弹窗）。
 * 队列卡片高度固定为 80 像素，属性窗口不提供高度修改项。
 */
Window {
    id: root
    objectName: "queuePropertiesWindow"
    property var controller: null
    property var eventPropertiesDialog: null

    property string queueId: ""
    property var queueInfo: ({})
    property var events: []
    property string selectedEventId: ""   // 当前选中的事件（删除按钮作用于它）
    property var addableTypes: []        // 该队列可添加的事件类型 [{typeId, name}]

    title: qsTr("队列属性")
    width: 680
    height: 480
    minimumWidth: 520
    minimumHeight: 360

    readonly property var colorPresets: ["#F5A623", "#E24A4A", "#4A90E2", "#7B1FA2",
                                         "#009688", "#F06292", "#8BC34A", "#607D8B"]
    // 演出运行中禁止一切属性修改，仍允许查看与选中事件。
    readonly property bool editable: root.controller && !root.controller.running
                                     && root.queueId !== ""

    function openFor(queueId) {
        root.queueId = queueId
        root.loadQueue()
        root.show()
        root.raise()
        root.requestActivate()
    }

    /** 调试用：打开第一个队列的属性窗口。 */
    function openFirst() {
        const list = root.controller ? root.controller.queues : []
        if (list.length === 0)
            return
        root.openFor(list[0].id)
    }

    function loadQueue() {
        const list = root.controller ? root.controller.queues : []
        root.queueInfo = ({})
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === root.queueId) {
                root.queueInfo = list[i]
                break
            }
        }
        // 事件模型使用普通 JS 数组（C++ 返回的 QVariantList 直接做模型时委托读不到数据）。
        const raw = root.controller ? root.controller.queueEvents(root.queueId) : []
        const events = []
        for (let i = 0; i < raw.length; ++i) {
            const item = raw[i]
            events.push({
                "id": item.id,
                "name": item.name,
                "typeId": item.typeId,
                "timeMs": item.timeMs,
                "enabled": item.enabled,
                "method": item.method,
                "methodSlot": item.methodSlot,
                "targetPoint": item.targetPoint,
                "value": item.value
            })
        }
        root.events = events
        // 选中项若已被删除则清除。
        let stillExists = false
        for (let i = 0; i < root.events.length; ++i) {
            if (root.events[i].id === root.selectedEventId) {
                stillExists = true
                break
            }
        }
        if (!stillExists)
            root.selectedEventId = ""
        root.refreshAddableTypes()
    }

    /** 该队列可添加的事件类型：类型注册表中与本队列兼容的类型。 */
    function refreshAddableTypes() {
        const result = []
        if (root.controller && root.queueId !== "") {
            const palette = root.controller.palette
            for (let i = 0; i < palette.length; ++i) {
                const typeId = palette[i].typeId
                if (root.controller.canAddEvent(root.queueId, typeId))
                    result.push({ "typeId": typeId, "name": root.typeName(typeId) })
            }
        }
        root.addableTypes = result
        if (typeCombo.currentIndex >= result.length)
            typeCombo.currentIndex = result.length > 0 ? 0 : -1
    }

    /** 添加事件：以当前播放位置为触发时间，添加后选中新事件。 */
    function addEvent() {
        if (!root.controller || root.queueId === "" || !root.editable)
            return
        const types = root.addableTypes
        if (types.length === 0)
            return
        const index = (typeCombo.currentIndex >= 0 && typeCombo.currentIndex < types.length)
            ? typeCombo.currentIndex : 0
        const before = []
        const oldEvents = root.controller.queueEvents(root.queueId)
        for (let i = 0; i < oldEvents.length; ++i)
            before.push(oldEvents[i].id)
        const timeMs = root.controller.timeline.currentMs
        if (!root.controller.addEvent(root.queueId, types[index].typeId, timeMs))
            return
        const newEvents = root.controller.queueEvents(root.queueId)
        for (let i = 0; i < newEvents.length; ++i) {
            if (before.indexOf(newEvents[i].id) < 0) {
                root.selectedEventId = newEvents[i].id
                break
            }
        }
        root.loadQueue()
    }

    /** 删除选中的事件。 */
    function deleteSelectedEvent() {
        if (!root.controller || root.queueId === "" || root.selectedEventId === ""
            || !root.editable)
            return
        root.controller.removeEvent(root.queueId, root.selectedEventId)
        root.selectedEventId = ""
        root.loadQueue()
    }

    /** 事件的触发内容摘要：方法（槽位）或点位与写入值。 */
    function eventContent(event) {
        if (event.method !== undefined && event.method !== "") {
            return event.method + (event.methodSlot > 0 ? " #" + event.methodSlot : "")
        }
        if (event.targetPoint !== undefined && event.targetPoint !== "") {
            const value = event.value !== undefined ? event.value : ""
            return event.targetPoint + (value !== "" ? " = " + value : "")
        }
        return qsTr("—")
    }

    function typeName(typeId) {
        return root.controller ? root.controller.typeDisplayName(typeId) : typeId
    }

    function eventTime(ms) {
        return root.controller ? root.controller.formatTime(ms) : String(ms)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        Text {
            text: qsTr("队列属性")
            font.bold: true
            color: "#222222"
        }

        // 队列属性
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 8
            rowSpacing: 6

            Text { text: qsTr("名称"); color: "#8C8C8C"; font.pixelSize: 11 }
            TextField {
                id: nameField
                objectName: "queuePropertiesNameField"
                Layout.fillWidth: true
                font.pixelSize: 11
                text: root.queueInfo.name !== undefined ? root.queueInfo.name : ""
                enabled: root.editable
                onEditingFinished: function () {
                    if (root.controller && text !== "" && text !== root.queueInfo.name)
                        root.controller.setQueueName(root.queueId, text)
                }
            }

            Text { text: qsTr("类型"); color: "#8C8C8C"; font.pixelSize: 11 }
            Text {
                objectName: "queuePropertiesTypeValue"
                text: root.queueInfo.typeId !== undefined ? root.typeName(root.queueInfo.typeId) : ""
                color: "#222222"
                font.pixelSize: 12
                font.bold: true
            }

            Text { text: qsTr("颜色"); color: "#8C8C8C"; font.pixelSize: 11 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    width: 16
                    height: 16
                    radius: 3
                    color: root.queueInfo.color !== undefined ? root.queueInfo.color : "#F5A623"
                    border.color: "#BDBDBD"
                }
                TextField {
                    objectName: "queuePropertiesColorField"
                    Layout.preferredWidth: 100
                    font.pixelSize: 11
                    text: root.queueInfo.color !== undefined ? root.queueInfo.color : ""
                    enabled: root.editable
                    onEditingFinished: function () {
                        if (root.controller)
                            root.controller.setQueueColor(root.queueId, text)
                    }
                }
                Repeater {
                    model: root.colorPresets
                    delegate: Rectangle {
                        width: 16
                        height: 16
                        radius: 3
                        color: modelData
                        border.color: "#BDBDBD"
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            enabled: root.editable
                            onClicked: {
                                if (root.controller)
                                    root.controller.setQueueColor(root.queueId, modelData)
                            }
                        }
                    }
                }
            }

            Text { text: qsTr("使能"); color: "#8C8C8C"; font.pixelSize: 11 }
            CheckBox {
                objectName: "queuePropertiesEnabledCheck"
                text: qsTr("启用该队列")
                font.pixelSize: 11
                checked: root.queueInfo.enabled !== undefined ? root.queueInfo.enabled : true
                enabled: root.editable
                onToggled: {
                    if (root.controller)
                        root.controller.setQueueEnabled(root.queueId, checked)
                }
            }

            Text { text: qsTr("轨道宽度"); color: "#8C8C8C"; font.pixelSize: 11 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                TextField {
                    id: widthField
                    objectName: "queuePropertiesWidthField"
                    Layout.preferredWidth: 100
                    font.pixelSize: 11
                    text: root.queueInfo.widthPx !== undefined ? String(root.queueInfo.widthPx) : ""
                    enabled: root.editable
                    validator: IntValidator { bottom: 240; top: 20000 }
                    onEditingFinished: {
                        const value = parseFloat(text)
                        if (!isNaN(value) && root.controller)
                            root.controller.setQueueWidth(root.queueId, value)
                    }
                }
                Text {
                    objectName: "queuePropertiesWidthHint"
                    text: qsTr("像素：事件轨道的横向宽度，与时间轴同一比例，决定该队列可见的时间长度")
                    color: "#9E9E9E"
                    font.pixelSize: 10
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
            }

            // 卡片高度固定，属性窗口不提供修改项。
            Text {
                objectName: "queuePropertiesHeightNote"
                Layout.columnSpan: 2
                text: qsTr("队列卡片高度固定为 80 像素，不可修改")
                color: "#9E9E9E"
                font.pixelSize: 10
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#E0E0E0"
        }

        // 事件信息列表
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("事件信息")
                font.bold: true
                color: "#222222"
            }
            Text {
                text: qsTr("共 %1 个事件").arg(root.events.length)
                color: "#8C8C8C"
                font.pixelSize: 11
            }
            Item { Layout.fillWidth: true }

            // 新增事件：选择事件类型后按当前播放位置加入本队列
            ComboBox {
                id: typeCombo
                objectName: "queuePropertiesEventTypeCombo"
                Layout.preferredWidth: 110
                font.pixelSize: 11
                model: root.addableTypes
                textRole: "name"
                enabled: root.editable && root.addableTypes.length > 0
            }
            Button {
                objectName: "queuePropertiesAddEventButton"
                text: qsTr("添加事件")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable && root.addableTypes.length > 0
                onClicked: root.addEvent()
            }
            Button {
                objectName: "queuePropertiesDeleteEventButton"
                text: qsTr("删除事件")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable && root.selectedEventId !== ""
                onClicked: root.deleteSelectedEvent()
            }
        }

        // 表头
        Rectangle {
            Layout.fillWidth: true
            height: 24
            color: "#F5F5F5"
            border.color: "#E6E6E6"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                spacing: 4
                Text { text: qsTr("名称"); font.pixelSize: 11; color: "#555555"; Layout.preferredWidth: 150 }
                Text { text: qsTr("触发时间"); font.pixelSize: 11; color: "#555555"; Layout.preferredWidth: 110 }
                Text { text: qsTr("类型"); font.pixelSize: 11; color: "#555555"; Layout.preferredWidth: 90 }
                Text { text: qsTr("触发内容"); font.pixelSize: 11; color: "#555555"; Layout.fillWidth: true }
                Text { text: qsTr("使能"); font.pixelSize: 11; color: "#555555"; Layout.preferredWidth: 40 }
            }
        }

        ListView {
            id: eventList
            objectName: "queueEventsListView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.events
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                id: eventRow
                objectName: "queueEventRow-" + modelData.id
                width: ListView.view.width
                height: 26
                readonly property bool selected: root.selectedEventId === modelData.id
                color: selected ? "#E3F2FD" : (index % 2 === 0 ? "#FFFFFF" : "#FAFAFA")
                border.color: selected ? "#1565C0" : "#EEEEEE"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    spacing: 4

                    Text {
                        text: modelData.name !== undefined ? modelData.name : modelData.id
                        font.pixelSize: 11
                        color: modelData.enabled ? "#222222" : "#9E9E9E"
                        elide: Text.ElideRight
                        Layout.preferredWidth: 150
                    }
                    Text {
                        text: root.eventTime(modelData.timeMs)
                        font.pixelSize: 11
                        color: "#555555"
                        Layout.preferredWidth: 110
                    }
                    Text {
                        text: root.typeName(modelData.typeId)
                        font.pixelSize: 11
                        color: "#555555"
                        elide: Text.ElideRight
                        Layout.preferredWidth: 90
                    }
                    Text {
                        text: root.eventContent(modelData)
                        font.pixelSize: 11
                        color: "#555555"
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        text: modelData.enabled ? qsTr("是") : qsTr("否")
                        font.pixelSize: 11
                        color: modelData.enabled ? "#2E7D32" : "#9E9E9E"
                        Layout.preferredWidth: 40
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: root.selectedEventId = modelData.id
                    onDoubleClicked: {
                        root.selectedEventId = modelData.id
                        if (root.eventPropertiesDialog)
                            root.eventPropertiesDialog.showFor(root.queueId,
                                                              modelData.id,
                                                              modelData.typeId)
                    }
                }
            }
        }

        Text {
            text: qsTr("暂无事件")
            visible: root.events.length === 0
            color: "#8C8C8C"
            font.pixelSize: 11
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                objectName: "queuePropertiesCloseButton"
                text: qsTr("关闭")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.close()
            }
        }
    }

    // 属性变化后刷新显示（队列改名、颜色等）。
    Connections {
        target: root.controller
        function onQueuesChanged() {
            if (root.visible)
                root.loadQueue()
        }
        // 演出运行中不能新增事件：可添加类型列表随之变化。
        function onStatusChanged() {
            if (root.visible)
                root.refreshAddableTypes()
        }
    }

    Component.onCompleted: {
        const screen = Screen.primaryScreen
        if (screen) {
            const area = screen.availableGeometry
            root.x = area.x + Math.max(0, (area.width - root.width) / 2)
            root.y = area.y + Math.max(0, (area.height - root.height) / 2)
        }
    }
}
