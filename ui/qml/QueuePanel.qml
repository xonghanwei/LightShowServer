import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 队列面板：上方为标签工具栏（左侧"队列"标签，最右侧为删除队列按钮），
 * 下方为可纵向排列的队列卡片。每个队列卡片左侧是颜色条、齿轮设置、复制图标与
 * 队列名称标签（单行），右侧是事件轨道容器（可拖入事件卡片）。
 * 队列卡片高度固定为 80 像素并铺满面板宽度；底部滑块只滚动卡片内的事件轨道内容，
 * 左侧队列信息不随之移动。
 */
Rectangle {
    id: root
    property var controller: null
    property var eventPropertiesWindow: null
    property var queuePropertiesDialog: null

    // 时间轴卡片引用：事件轨道与它共享缩放比例和视口比例。
    property var timelineCard: null

    property string selectedQueueId: ""     // 当前选中的队列（删除按钮作用于它）
    property string selectedEventId: ""     // 当前选中的事件卡片（蓝色边框）
    property string selectedEventQueueId: "" // 选中事件所在队列
    property string hoverQueueId: ""        // 拖动排序时指针所在卡片
    property string draggingQueueId: ""     // 正在拖动排序的队列
    property int dragOriginalIndex: -1
    property int dropTargetIndex: -1
    property bool hourStepArmed: false      // Shift+Tab 后进入 1 小时步进待命状态
    /** 拖放提示：拖进来的事件与队列不兼容时给出原因（不兼容就放不进去）。 */
    property string dropHintText: ""

    // 选中队列时清除事件选择，保证同一时刻只有一张事件卡片高亮。
    // 网关选项：默认网关 + 项目里已配置的网关。
    function gatewayOptions() {
        const result = [{ "id": "", "name": qsTr("默认网关"), "enabled": true }]
        const info = root.controller ? root.controller.projectInfo : null
        const list = info && info.gateways ? info.gateways : []
        for (let i = 0; i < list.length; ++i) {
            const gw = list[i]
            result.push({
                "id": gw.id,
                "name": (gw.enabled === false ? qsTr("（未启用）") : "") + gw.name,
                "enabled": gw.enabled !== false
            })
        }
        return result
    }

    function selectQueue(queueId) {
        root.selectedQueueId = queueId
        root.selectedEventId = ""
        root.selectedEventQueueId = ""
    }

    function selectEvent(queueId, eventId) {
        root.selectedQueueId = queueId
        root.selectedEventQueueId = queueId
        root.selectedEventId = eventId
        // 换了事件：解除小时步进待命，避免误把 A/S 当成小时移动。
        root.hourStepArmed = false
        hourStepTimer.stop()
        root.forceActiveFocus()
    }

    function moveSelectedEvent(deltaMs) {
        if (!root.controller || root.selectedEventId === ""
            || root.selectedEventQueueId === "" || root.controller.running)
            return
        const current = Number(root.controller.eventProperty(root.selectedEventQueueId,
                                                              root.selectedEventId,
                                                              "timeMs"))
        if (!isFinite(current))
            return
        // 事件时间相对演出起点：先换成绝对时刻，按约束夹取，再换回相对码。
        // 允许移到演出起点之前（相对码可以为负）；开了「事件限制在表演时间内」则夹回区间内。
        const start = root.showStartMs >= 0 ? root.showStartMs : 0
        const absolute = root.constrainAbsoluteMs(current + deltaMs + start)
        const next = absolute - start
        root.controller.setEventProperties(root.selectedEventQueueId,
                                            root.selectedEventId,
                                            { "timeMs": next })
    }

    // 事件卡片只显示到秒；12 小时制的 AM/PM 保留。
    function displayEventTime(ms) {
        if (!root.controller)
            return ""
        return root.controller.formatTime(ms).replace(/\.\d{3}/, "")
    }

    // 项目表演区间：事件绝对时刻落在区间之外时灰显；结束时间未设置则没有上界。
    readonly property double showStartMs: root.controller
                                          ? root.controller.timeline.showStartMs : 0
    readonly property double showEndMs: root.controller
                                        ? root.controller.timeline.showEndMs : -1
    // 当前演出时刻（绝对）：与事件轨道同一套坐标，置灰判定才不出错。
    readonly property double showCurrentAbsoluteMs: root.controller
                                        ? root.controller.timeline.currentAbsoluteMs : 0

    // 绝对时刻 → 相对演出起点的毫秒码（领域模型用相对码存事件时间）。
    /** 项目属性「事件限制在表演时间内」：开启后事件必须落在表演时间范围内。 */
    readonly property bool constrainEventsToShowWindow:
        // 直接读项目信息里的标志：属性改动会触发 projectInfoChanged，绑定随之刷新。
        root.controller && root.controller.projectInfo
        ? root.controller.projectInfo.constrainEventsToShowWindow === "true" : false

    // 约束打开时把绝对时刻夹进表演区间；没开约束就原样返回（24 小时轴上自由摆放）。
    function constrainAbsoluteMs(absoluteMs) {
        if (!root.constrainEventsToShowWindow)
            return absoluteMs
        if (root.showStartMs < 0 || root.showEndMs <= root.showStartMs)
            return absoluteMs
        return Math.max(root.showStartMs, Math.min(root.showEndMs, absoluteMs))
    }

    function absoluteToRelativeMs(absoluteMs) {
        // 相对演出起点的毫秒码：允许为负（事件早于表演开始时刻），
        // 事件卡片才能在 24 小时轴上自由摆放。
        const start = root.showStartMs >= 0 ? root.showStartMs : 0
        return absoluteMs - start
    }
    function eventOutsideShow(eventData) {
        if (!eventData)
            return false
        const absolute = typeof eventData.absoluteTimeMs === "number"
                         ? eventData.absoluteTimeMs
                         : eventData.timeMs + root.showStartMs
        const start = root.showStartMs >= 0 ? root.showStartMs : 0
        if (absolute < start)
            return true
        return root.showEndMs >= 0 && absolute > root.showEndMs
    }

    // 名称按卡片当前宽度取前 2~6 个汉字，避免撑出卡片。
    function displayEventName(name, fontSize) {
        const chars = Array.from(name ? name : "")
        if (chars.length <= 2)
            return chars.join("")
        const perChar = fontSize > 0 ? fontSize : 12
        const maxChars = Math.max(2, Math.min(6,
            Math.floor(Math.max(0, root.eventWidth - 8) / perChar)))
        return chars.length <= maxChars ? chars.join("") : chars.slice(0, maxChars).join("")
    }

    readonly property int cardHeight: 100         // 队列卡片高度：固定不可修改，容纳事件三行文字与底部图标
    // 左侧信息面板宽度：卡片左边距 8 + 面板 142 = 150，与时间轴刻度区（150px）对齐，
    // 保证队列轨道与时间轴刻度使用同一横向原点。
    readonly property int leftPanelWidth: 142
    // 队列卡片左边距：卡片左侧留出的空白。
    readonly property int cardMargin: 8
    // 事件轨道可视宽度：列表宽度减去卡片左边距与左侧信息面板。
    // 与时间轴刻度区等宽（时间轴左侧留了 150px 刻度栏，队列侧也是 8 + 142）：
    // 两边看的是同一段时间，事件才与刻度对齐，两个滑块才对得上。
    // 缺了这个值，轨道内容宽度会算成 NaN，事件位置与滑块比例都会乱。
    readonly property real eventViewportWidth: Math.max(1,
        flick.width - root.cardMargin - root.leftPanelWidth)
    // 队列自定义轨道宽度：队列数据里没有自定义宽度时用默认值 240px。
    readonly property real maxQueueTrackWidth: {
        let max = 240
        if (!root.controller)
            return max
        const queueList = root.controller.queues
        for (let i = 0; i < queueList.length; ++i) {
            const width = queueList[i].widthPx
            if (typeof width === "number" && width > max)
                max = width
        }
        return max
    }

    // 事件容器几何：卡片高度减去轨道头部，再减去事件卡片上边距，得到事件可用高度。
    readonly property real trackHeaderHeight: 22
    readonly property real eventTopMargin: 6
    readonly property real eventViewportHeight: Math.max(1,
        root.cardHeight - root.trackHeaderHeight)
    readonly property real maxEventHeight: Math.max(1,
        root.eventViewportHeight - root.eventTopMargin)

    // 事件卡片统一标准尺寸：固定基准值乘时间轴缩放倍率，类型与队列属性不再单独决定大小。
    readonly property real baseEventWidth: 70
    readonly property real baseEventHeight: root.maxEventHeight
    readonly property real minEventWidth: 20
    readonly property real maxEventWidth: 100
    readonly property real zoomScale: root.controller
                                      ? root.controller.timeline.zoom : 1
    // 宽度随缩放变化，但固定跨度上限 100px、下限 20px。
    readonly property real eventWidth: Math.max(root.minEventWidth,
        Math.min(root.maxEventWidth, root.baseEventWidth * root.zoomScale))
    // 高度按缩放增长，但上限就是事件容器扣除上边距后的可用高度，避免文字与图标被裁切。
    readonly property real eventHeight: Math.min(root.baseEventHeight * root.zoomScale,
                                                 root.maxEventHeight)
    // 轨道内容宽度取时间轴同一缩放下的内容宽度与队列自定义宽度中较大者。
    // 时间轴缩放变了，内容宽度跟着变，两个滑块的量程始终同步。
    readonly property real trackContentWidth: Math.max(root.eventViewportWidth,
        root.controller ? root.controller.timeline.contentWidthPx : 0,
        root.maxQueueTrackWidth)
    readonly property real maxTrackScroll: Math.max(0, root.trackContentWidth - root.eventViewportWidth)

    // 队列底部滑块与时间轴的滑动条共用一把尺子：
    // 两边都用「可视窗口占全部内容的比例」表示位置与手柄宽度，
    // 缩放一致时比例就是同一把尺子，拖到最右两边同时到头。
    readonly property real timelineVisibleRatio: root.timelineCard
        ? Math.max(0.02, Math.min(1, root.timelineCard.viewportSpanMs
                                  / Math.max(1, root.timelineCard.contentSpanMs))) : 1

    // 所有队列卡片共享同一个事件轨道视口位置。
    property real trackX: 0
    property bool linkingTrack: false

    // 事件轨道视口在轨道全部内容里的位置（0 = 最左，1 = 最右）。
    readonly property real trackRatio: root.maxTrackScroll > 0
        ? Math.max(0, Math.min(1, root.trackX / root.maxTrackScroll)) : 0

    function setTrackX(value, syncTimeline) {
        const next = Math.max(0, Math.min(root.maxTrackScroll, value))
        if (Math.abs(root.trackX - next) > 0.5)
            root.trackX = next
        if (syncTimeline)
            root.applyTrackToTimeline()
    }

    // 队列滑块 → 时间轴：按同一比例联动。
    // 两边都是「可视窗口在全部内容里的位置」，比例相同即同一把尺子，
    // 拖到最右时两个滑块同时到头。
    function applyTrackToTimeline() {
        if (!root.timelineCard || root.linkingTrack)
            return
        root.linkingTrack = true
        root.timelineCard.scrollViewportToRatio(root.trackRatio)
        root.linkingTrack = false
    }

    // 时间轴 → 队列滑块：无论拖动顶部位置滑块还是下方滑动条，都同步事件轨道位置。
    function syncFromTimeline() {
        if (!root.timelineCard || root.linkingTrack)
            return
        root.linkingTrack = true
        root.setTrackX(root.timelineCard.viewportRatio * root.maxTrackScroll, false)
        root.linkingTrack = false
    }

    color: "#FFFFFF"
    border.color: "#E0E0E0"
    // 事件卡片选中后由本面板接收方向键/组合键。
    focus: true

    // Shift+Tab 进入 1 小时步进待命状态，5 秒内按 A/S 生效。
    // 窗口给得长一些：用户想一下再按也不会失效（秒/分钟是单键，没有这个问题）。
    Timer {
        id: hourStepTimer
        interval: 5000
        onTriggered: root.hourStepArmed = false
    }

    Keys.onPressed: function (event) {
        if (!root.controller || root.selectedEventId === "" || root.controller.running)
            return
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0
        const alt = (event.modifiers & Qt.AltModifier) !== 0
        if (ctrl || alt)
            return

        if (shift && event.key === Qt.Key_Tab) {
            root.hourStepArmed = true
            hourStepTimer.restart()
            event.accepted = true
            return
        }

        if (root.hourStepArmed && (event.key === Qt.Key_A || event.key === Qt.Key_S)) {
            root.moveSelectedEvent(event.key === Qt.Key_A ? -3600000 : 3600000)
            root.hourStepArmed = false
            hourStepTimer.stop()
            event.accepted = true
            return
        }

        if (shift && event.key === Qt.Key_A) {
            root.moveSelectedEvent(-60000)
            event.accepted = true
            return
        }
        if (shift && event.key === Qt.Key_S) {
            root.moveSelectedEvent(60000)
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Left) {
            root.moveSelectedEvent(-1000)
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Right) {
            root.moveSelectedEvent(1000)
            event.accepted = true
        }
    }

    Connections {
        target: root.timelineCard
        function onViewportRatioChanged() { root.syncFromTimeline() }
    }

    Connections {
        target: root.controller
        function onTimelineChanged() { root.syncFromTimeline() }
    }

    Component.onCompleted: root.syncFromTimeline()

    function queueIndexOf(queueId) {
        const count = queuesRepeater.count
        for (let i = 0; i < count; ++i) {
            const item = queuesRepeater.itemAt(i)
            if (item && item.queueId === queueId)
                return i
        }
        return -1
    }

    // 指针（全局坐标）对应的插入位置：其上方其它队列的数量
    function computeDropIndex(globalY) {
        const count = queuesRepeater.count
        let insertPos = 0
        for (let i = 0; i < count; ++i) {
            const item = queuesRepeater.itemAt(i)
            if (!item || item.queueId === root.draggingQueueId)
                continue
            const middle = item.mapToGlobal(0, item.height / 2).y
            if (globalY > middle)
                insertPos++
        }
        return insertPos
    }

    function beginDrag(queueId) {
        // 演出运行中不允许调整队列顺序：不进入拖拽状态，点击仍按选中处理。
        if (root.controller && root.controller.running)
            return
        root.draggingQueueId = queueId
        root.dragOriginalIndex = root.queueIndexOf(queueId)
        root.dropTargetIndex = root.dragOriginalIndex
    }

    function updateDrag(globalY) {
        if (!root.draggingQueueId)
            return
        root.dropTargetIndex = root.computeDropIndex(globalY)
        let hover = ""
        for (let i = 0; i < queuesRepeater.count; ++i) {
            const item = queuesRepeater.itemAt(i)
            if (!item)
                continue
            const top = item.mapToGlobal(0, 0).y
            const bottom = item.mapToGlobal(0, item.height).y
            if (globalY >= top && globalY <= bottom) {
                hover = item.queueId
                break
            }
        }
        root.hoverQueueId = hover
    }

    // 松开后按步进方式移动队列（核心 moveQueue 为相对位移）。
    function endDrag() {
        const queueId = root.draggingQueueId
        const from = root.dragOriginalIndex
        const to = root.dropTargetIndex
        root.draggingQueueId = ""
        root.dragOriginalIndex = -1
        root.dropTargetIndex = -1
        root.hoverQueueId = ""
        if (!root.controller || from < 0 || to < 0 || to === from)
            return
        const step = to > from ? 1 : -1
        for (let i = 0; i < Math.abs(to - from); ++i)
            root.controller.moveQueue(queueId, step)
    }

    function deleteSelectedQueue() {
        if (!root.controller || root.selectedQueueId === "")
            return
        const queueId = root.selectedQueueId
        root.selectedQueueId = ""
        root.selectedEventId = ""
        root.selectedEventQueueId = ""
        root.controller.removeQueue(queueId)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 标签工具栏：左侧为"队列"标签，最右侧为删除队列按钮。
        Rectangle {
            Layout.fillWidth: true
            height: 40
            color: "#F5F5F5"
            border.color: "#E6E6E6"

            RowLayout {
                anchors.fill: parent
                anchors.margins: 4
                spacing: 6

                Text {
                    text: qsTr("队列")
                    font.bold: true
                    color: "#222222"
                    elide: Text.ElideRight
                }
                Item { Layout.fillWidth: true }
                ComboBox {
                    id: queueTypeCombo
                    objectName: "queueTypeCombo"
                    width: 150
                    textRole: "name"
                    model: root.controller ? queueTypes() : []
                    // 下拉框显示中文类型名，内部仍保留 typeId 供新增队列使用。
                    function queueTypes() {
                        if (!root.controller)
                            return []
                        const result = []
                        const palette = root.controller.palette
                        for (let i = 0; i < palette.length; ++i) {
                            const entry = palette[i]
                            const name = entry.name && entry.name !== ""
                                         ? entry.name : entry.typeId
                            result.push({ name: name, typeId: entry.typeId })
                        }
                        return result
                    }
                    Component.onCompleted: {
                        if (queueTypeCombo.count > 0)
                            currentIndex = 0
                    }
                }
                Button {
                    objectName: "addQueueButton"
                    text: qsTr("新增队列")
                    enabled: root.controller && !root.controller.running
                    onClicked: function () {
                        if (!root.controller)
                            return
                        const index = queueTypeCombo.currentIndex
                        const items = queueTypeCombo.model
                        if (index >= 0 && index < items.length
                            && items[index].typeId !== "")
                            root.controller.addQueue(items[index].typeId)
                    }
                }
                // 小时步进待命提示：Shift+Tab 之后这里会亮一下，提醒可以按 A/S 移动一小时。
                Text {
                    objectName: "hourStepHintText"
                    visible: root.hourStepArmed
                    text: qsTr("小时步进待命：按 A/S 移动 1 小时")
                    color: "#1565C0"
                    font.pixelSize: 10
                    Layout.rightMargin: 8
                }
                Button {
                    objectName: "deleteQueueButton"
                    text: qsTr("删除队列")
                    enabled: root.controller && root.selectedQueueId !== ""
                              && !root.controller.running
                    onClicked: function () { root.deleteSelectedQueue() }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

            // 列表与垂直滚动条叠放在这一层：滚动条不占布局宽度，
            // 队列事件轨道的视口才能与时间轴刻度区等宽，两个滑块才对得上。
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                    // 拖放提示（事件类型与队列不兼容时说明原因）
                    Text {
                        Layout.fillWidth: true
                        visible: root.dropHintText !== ""
                        text: root.dropHintText
                        color: "#C62828"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }

                    Flickable {
                        id: flick
                        objectName: "queueFlick"
                        anchors.fill: parent
                        clip: true
                        // 整行队列卡片只做纵向滚动；横向滚动交给每张卡片的事件轨道。
                        contentWidth: flick.width
                        contentHeight: column.implicitHeight + 8
                        boundsBehavior: Flickable.StopAtBounds
                        // 明确禁止整行卡片横向拖动；横向交互只发生在事件轨道内部。
                        flickableDirection: Flickable.VerticalFlick

                        ColumnLayout {
                            id: column
                            // 与列表等宽：队列卡片铺到面板右边缘，
                            // 事件轨道的可视宽度才能与时间轴刻度区一致。
                            width: Math.max(1, flick.width)
                            spacing: 8

                            Repeater {
                                id: queuesRepeater
                                objectName: "queuesRepeater"
                                model: root.controller ? root.controller.queues : []
                                delegate: Rectangle {
                                    id: queueCard
                                    objectName: "queueCard-" + modelData.id
                                    property var queueData: modelData
                                    property string queueId: queueData.id
                                    property string queueName: queueData.name
                                    readonly property bool selected: root.selectedQueueId === queueId

                                    // 卡片铺满面板宽度，事件轨道的横向内容另由底部滑块滚动。
                                    // 右侧不留空：轨道视口要与时间轴刻度区等宽，两边才对得上。
                                    Layout.preferredWidth: Math.max(root.leftPanelWidth + 120,
                                                                    column.width - 8)
                                    Layout.maximumWidth: Math.max(root.leftPanelWidth + 120,
                                                                  column.width - 8)
                                    Layout.preferredHeight: root.cardHeight
                                    Layout.leftMargin: 8
                                    Layout.rightMargin: 0
                                    Layout.topMargin: 4
                                    height: root.cardHeight
                                    color: "#FFFFFF"
                                    border.width: selected ? 2 : 1
                                    border.color: selected ? queueData.color
                                                : (root.hoverQueueId === queueId ? "#90CAF9" : "#D6D6D6")
                                    radius: 4
                                    opacity: queueData.enabled ? 1.0 : 0.6

                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 0

                                        // 左侧：上层队列名称，下层工具图标
                                        Rectangle {
                                            id: leftPanel
                                            objectName: "queueLeftPanel-" + queueId
                                            Layout.preferredWidth: root.leftPanelWidth
                                            Layout.minimumWidth: root.leftPanelWidth
                                            Layout.maximumWidth: root.leftPanelWidth
                                            Layout.fillHeight: true
                                            color: "#F5F7F9"
                                            radius: 4

                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: root.selectQueue(queueId)
                                            }

                                            // 颜色条：整列贯通，标识队列颜色
                                            Rectangle {
                                                objectName: "queueColorBar-" + queueId
                                                anchors.left: parent.left
                                                anchors.top: parent.top
                                                anchors.bottom: parent.bottom
                                                anchors.margins: 4
                                                width: 6
                                                color: queueData.color
                                                radius: 2
                                            }

                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 14
                                                anchors.rightMargin: 6
                                                anchors.topMargin: 8
                                                anchors.bottomMargin: 8
                                                spacing: 4

                                                // 上层：队列名称（改名在队列属性窗口中进行）
                                                Text {
                                                    objectName: "queueNameLabel-" + queueId
                                                    text: queueCard.queueName !== ""
                                                          ? queueCard.queueName : qsTr("未命名队列")
                                                    color: "#222222"
                                                    font.bold: true
                                                    font.pixelSize: 12
                                                    elide: Text.ElideRight
                                                    verticalAlignment: Text.AlignVCenter
                                                    Layout.fillWidth: true
                                                    Layout.fillHeight: true
                                                }

                                                // 下层：工具图标（后续可在此追加图标，如使能图标）
                                                RowLayout {
                                                    objectName: "queueToolRow-" + queueId
                                                    Layout.fillWidth: true
                                                    spacing: 4

                                                    // 齿轮：打开队列属性设置窗口
                                                    Item {
                                                        objectName: "queueSettingsButton-" + queueId
                                                        width: 20
                                                        height: 20
                                                        // 演出运行中禁止修改队列属性：整个按钮连同图标一起置灰。
                                                        enabled: root.controller && !root.controller.running
                                                        opacity: enabled ? 1.0 : 0.4

                                                        Canvas {
                                                            id: gearIcon
                                                            anchors.centerIn: parent
                                                            width: 13
                                                            height: 13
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
                                                                ctx.fillStyle = "#5C6BC0"
                                                                ctx.fill()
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
                                                                if (root.queuePropertiesDialog)
                                                                    root.queuePropertiesDialog.openFor(queueId)
                                                            }
                                                        }
                                                    }

                                                    // 复制：复制本队列并追加到末尾
                                                    Item {
                                                        objectName: "queueCopyButton-" + queueId
                                                        width: 20
                                                        height: 20

                                                        Canvas {
                                                            id: copyIcon
                                                            anchors.centerIn: parent
                                                            width: 13
                                                            height: 13
                                                            onPaint: {
                                                                const ctx = getContext("2d")
                                                                ctx.reset()
                                                                ctx.strokeStyle = "#5C6BC0"
                                                                ctx.lineWidth = 1.4
                                                                // 后层方框
                                                                ctx.strokeRect(1.5, 1.5, width - 5, height - 5)
                                                                // 前层方框
                                                                ctx.strokeRect(4, 4, width - 5, height - 5)
                                                            }
                                                        }

                                                        MouseArea {
                                                            anchors.fill: parent
                                                            cursorShape: Qt.PointingHandCursor
                                                            enabled: root.controller && !root.controller.running
                                                            onClicked: function () {
                                                                if (root.controller)
                                                                    root.controller.copyQueue(queueId)
                                                            }
                                                        }
                                                    }

                                                    // 网关图标：把本队列的事件触发内容发给选定的网关。
                                                    Item {
                                                        id: gatewayButton
                                                        objectName: "queueGatewayButton-" + queueId
                                                        width: 20
                                                        height: 20
                                                        enabled: root.controller && !root.controller.running
                                                        opacity: enabled ? 1.0 : 0.4
                                                        // 已关联网关时图标高亮：一眼看出这条轨道走哪个网关。
                                                        readonly property bool linked:
                                                            queueData.gatewayId !== undefined && queueData.gatewayId !== ""

                                                        Canvas {
                                                            id: gatewayIcon
                                                            anchors.centerIn: parent
                                                            width: 13
                                                            height: 13
                                                            onPaint: {
                                                                const ctx = getContext("2d")
                                                                ctx.reset()
                                                                ctx.strokeStyle = gatewayButton.linked ? "#1565C0" : "#9E9E9E"
                                                                ctx.lineWidth = 1.3
                                                                // 网关：方框 + 中间的上下箭头
                                                                ctx.strokeRect(0.7, 0.7, width - 1.4, height - 1.4)
                                                                ctx.beginPath()
                                                                ctx.moveTo(width / 2, height - 2.6)
                                                                ctx.lineTo(width / 2, 2.6)
                                                                ctx.moveTo(width / 2 - 2.3, 4.8)
                                                                ctx.lineTo(width / 2, 2.3)
                                                                ctx.lineTo(width / 2 + 2.3, 4.8)
                                                                ctx.stroke()
                                                            }
                                                        }

                                                        MouseArea {
                                                            anchors.fill: parent
                                                            cursorShape: Qt.PointingHandCursor
                                                            onClicked: gatewayPopup.open()
                                                        }

                                                        // 网关选择
                                                        Popup {
                                                            id: gatewayPopup
                                                            objectName: "queueGatewayPopup-" + queueId
                                                            y: parent.height + 2
                                                            width: 220
                                                            padding: 4
                                                            contentItem: Column {
                                                                spacing: 2
                                                                Repeater {
                                                                    model: root.gatewayOptions()
                                                                    delegate: Rectangle {
                                                                        width: 212
                                                                        height: 26
                                                                        radius: 3
                                                                        color: (modelData.id === (queueData.gatewayId === undefined ? "" : queueData.gatewayId))
                                                                               ? "#E3F2FD" : "transparent"
                                                                        Text {
                                                                            anchors.left: parent.left
                                                                            anchors.leftMargin: 6
                                                                            anchors.verticalCenter: parent.verticalCenter
                                                                            text: modelData.name
                                                                            color: "#222222"
                                                                            font.pixelSize: 11
                                                                            elide: Text.ElideRight
                                                                            width: parent.width - 12
                                                                        }
                                                                        MouseArea {
                                                                            anchors.fill: parent
                                                                            cursorShape: Qt.PointingHandCursor
                                                                            onClicked: {
                                                                                if (root.controller)
                                                                                    root.controller.setQueueGateway(queueId, modelData.id)
                                                                                gatewayPopup.close()
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }

                                                    Item { Layout.fillWidth: true }
                                                }
                                            }
                                        }

                                        // 右侧：事件轨道容器（可拖入事件卡片），宽度即"轨道宽度"
                                        Rectangle {
                                            id: trackCard
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            color: "#FAFAFA"
                                            border.color: "#EEEEEE"
                                            radius: 4
                                            clip: true

                                            // 事件容器上方的标签栏：选中队列时整条填充蓝色。
                                            Rectangle {
                                                id: trackHeader
                                                objectName: "queueSelectionTab-" + queueId
                                                anchors.top: parent.top
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                height: root.trackHeaderHeight
                                                color: queueCard.selected ? queueData.color : "#F0F2F5"
                                                radius: 4

                                                // 整条标签栏都可拖动排序；未拖动则按点击选中队列。
                                                MouseArea {
                                                    id: headerDragArea
                                                    objectName: "queueDragArea-" + queueId
                                                    anchors.fill: parent
                                                    cursorShape: Qt.SizeVerCursor
                                                    preventStealing: true
                                                    onPressed: function (mouse) {
                                                        mouse.accepted = true
                                                        root.beginDrag(queueId)
                                                    }
                                                    onPositionChanged: function (mouse) {
                                                        if (pressed) {
                                                            mouse.accepted = true
                                                            root.updateDrag(headerDragArea.mapToGlobal(mouse.x,
                                                                                                      mouse.y).y)
                                                        }
                                                    }
                                                    onReleased: {
                                                        const moved = root.dropTargetIndex !== root.dragOriginalIndex
                                                        root.endDrag()
                                                        if (!moved)
                                                            root.selectQueue(queueId)
                                                    }
                                                    onCanceled: root.endDrag()
                                                }

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 4
                                                    anchors.rightMargin: 4
                                                    spacing: 4

                                                    // 拖动排序手柄（自绘，避免字体缺字）
                                                    Rectangle {
                                                        id: grip
                                                        objectName: "queueDragHandle-" + queueId
                                                        width: 20
                                                        height: 18
                                                        color: root.draggingQueueId === queueId ? "#DCEBFB" : "transparent"
                                                        radius: 3

                                                        Column {
                                                            anchors.centerIn: parent
                                                            spacing: 2
                                                            Repeater {
                                                                model: 3
                                                                delegate: Rectangle {
                                                                    width: 12
                                                                    height: 2
                                                                    radius: 1
                                                                    color: queueCard.selected ? "#FFFFFF" : "#9E9E9E"
                                                                }
                                                            }
                                                        }

                                                    }

                                                    Text {
                                                        objectName: "queueSelectionTabLabel-" + queueId
                                                        text: queueCard.queueName !== ""
                                                              ? queueCard.queueName : qsTr("未命名队列")
                                                        color: queueCard.selected ? "#FFFFFF" : "#555555"
                                                        font.pixelSize: 11
                                                        elide: Text.ElideRight
                                                        verticalAlignment: Text.AlignVCenter
                                                        Layout.fillWidth: true
                                                    }
                                                }
                                            }

                                            // 事件轨道：只有这一层内容横向滚动，左侧队列信息保持不动。
                                            Flickable {
                                                id: trackFlick
                                                objectName: "queueEventFlick-" + queueId
                                                anchors.top: trackHeader.bottom
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                clip: true
                                                contentWidth: root.trackContentWidth
                                                contentHeight: height
                                                flickableDirection: Flickable.HorizontalFlick
                                                boundsBehavior: Flickable.StopAtBounds
                                                interactive: root.controller && !root.controller.running

                                                // 事件更新会重建队列委托；新 Flickable 默认从 0 开始，
                                                // 必须主动对齐共享视口，避免拖动事件后轨道位置跳回起点。
                                                Component.onCompleted: {
                                                    if (Math.abs(trackFlick.contentX - root.trackX) > 0.5)
                                                        trackFlick.contentX = root.trackX
                                                }

                                                // 所有队列卡片共享同一视口位置。
                                                Connections {
                                                    target: root
                                                    function onTrackXChanged() {
                                                        if (Math.abs(trackFlick.contentX - root.trackX) > 0.5)
                                                            trackFlick.contentX = root.trackX
                                                    }
                                                    function onTrackContentWidthChanged() {
                                                        if (trackFlick.contentX > root.maxTrackScroll)
                                                            trackFlick.contentX = root.maxTrackScroll
                                                    }
                                                }

                                                onContentXChanged: {
                                                    if (Math.abs(root.trackX - trackFlick.contentX) > 0.5)
                                                        root.setTrackX(trackFlick.contentX, true)
                                                }

                                                Item {
                                                    id: trackContent
                                                    width: root.trackContentWidth
                                                    height: parent.height

                                                    // 空白处点击选中队列；不吞掉按下事件，保留轨道横向拖动。
                                                    MouseArea {
                                                        anchors.fill: parent
                                                        propagateComposedEvents: true
                                                        onPressed: function (mouse) {
                                                            root.selectQueue(queueId)
                                                            mouse.accepted = false
                                                        }
                                                    }

                                                    DropArea {
                                                        id: dropArea
                                                        anchors.fill: parent
                                                        keys: ["eventType"]
                                                        onEntered: function (drag) {
                                                            const typeId = drag.getDataAsString("eventType")
                                                            const accepted = root.controller
                                                                && root.controller.canAddEvent(queueId, typeId)
                                                            drag.accepted = accepted
                                                            // 不能放时说明原因：否则看起来像拖放坏了。
                                                            root.dropHintText = accepted
                                                                ? ""
                                                                : qsTr("该事件类型不能放进「%1」队列").arg(queueData.name)
                                                        }
                                                        onExited: function (drag) {
                                                            root.dropHintText = ""
                                                        }
                                                        onDropped: function (drag) {
                                                            if (!root.controller)
                                                                return
                                                            const ppm = root.controller.timeline.pixelsPerMinute
                                                            if (ppm <= 0)
                                                                return
                                                            // 轨道与时间轴同一套绝对坐标，拖放位置换算成相对演出起点的毫秒码。
                                                            const maxMs = Math.max(0,
                                                                (root.trackContentWidth - root.eventWidth)
                                                                / ppm * 60000)
                                                            const absoluteMs = root.constrainAbsoluteMs(
                                                                Math.min(maxMs,
                                                                         Math.max(0, drag.x / ppm * 60000)))
                                                            const ms = root.absoluteToRelativeMs(absoluteMs)
                                                            root.controller.addEvent(queueId,
                                                                                     drag.getDataAsString("eventType"), ms)
                                                        }
                                                    }

                                                    Repeater {
                                                        objectName: "eventsRepeater-" + queueId
                                                        model: queueData.events
                                                        delegate: Rectangle {
                                                            id: eventItem
                                                            objectName: "eventItem-" + modelData.id
                                                            property var eventData: modelData
                                                            property real startX: 0
                                                            readonly property bool selected: root.selectedEventId === eventData.id
                                                            // 已触发、时刻已过去、超出表演区间或未使能的事件统一灰显；选中态仍优先显示蓝框。
                                                            readonly property bool dimmed: !eventData.enabled
                                                                                          || eventData.triggered === true
                                                                                          || eventData.absoluteTimeMs < root.showCurrentAbsoluteMs
                                                                                          || !eventData.triggerable
                                                                                          || root.eventOutsideShow(eventData)
                                                            readonly property real maxX: Math.max(0,
                                                                root.trackContentWidth - root.eventWidth)
                                                            // 统一标准尺寸按缩放倍率变化，位置始终夹在轨道内容内。
                                                            x: Math.min(eventData.xPx, eventItem.maxX)
                                                            y: root.eventTopMargin
                                                            width: root.eventWidth
                                                            height: root.eventHeight
                                                            color: eventItem.dimmed ? "#E0E0E0" : eventData.background
                                                            border.width: eventItem.selected ? 2 : 1
                                                            border.color: eventItem.selected
                                                                          ? queueData.color
                                                                          : (eventItem.dimmed ? "#BBBBBB" : eventData.borderColor)
                                                            radius: eventData.shape === "rounded" ? 6 : 0
                                                            opacity: !eventData.enabled ? 0.45
                                                                    : (eventItem.dimmed ? 0.6
                                                                        : (root.controller && root.controller.running ? 0.85 : 1.0))

                                                            // 三行内容：类型标签在上、触发时间居中、事件名称在下。
                                                            Rectangle {
                                                                id: typeBadge
                                                                objectName: "eventTypeBadge-" + eventData.id
                                                                anchors.top: parent.top
                                                                anchors.left: parent.left
                                                                anchors.right: parent.right
                                                                anchors.leftMargin: 4
                                                                anchors.rightMargin: 4
                                                                anchors.topMargin: 2
                                                                height: 14
                                                                radius: 2
                                                                color: eventItem.selected ? queueData.color : "#E0E0E0"
                                                                Text {
                                                                    id: typeText
                                                                    objectName: "eventTypeText-" + eventData.id
                                                                    anchors.fill: parent
                                                                    text: root.controller.typeDisplayName(eventData.typeId)
                                                                    color: eventItem.selected ? "#FFFFFF"
                                                                                              : (eventItem.dimmed ? "#757575" : "#424242")
                                                                    font.pixelSize: 10
                                                                    horizontalAlignment: Text.AlignHCenter
                                                                    verticalAlignment: Text.AlignVCenter
                                                                    elide: Text.ElideRight
                                                                }
                                                            }

                                                            Text {
                                                                id: timeText
                                                                objectName: "eventTimeText-" + eventData.id
                                                                anchors.top: typeBadge.bottom
                                                                anchors.left: parent.left
                                                                anchors.right: parent.right
                                                                anchors.leftMargin: 4
                                                                anchors.rightMargin: 4
                                                                height: 15
                                                                text: root.displayEventTime(eventData.absoluteTimeMs)
                                                                color: eventItem.dimmed ? "#757575" : eventData.textColor
                                                                font.pixelSize: 11
                                                                font.bold: true
                                                                elide: Text.ElideNone
                                                            }

                                                            Text {
                                                                id: nameText
                                                                objectName: "eventNameText-" + eventData.id
                                                                anchors.top: timeText.bottom
                                                                anchors.left: parent.left
                                                                anchors.right: parent.right
                                                                anchors.leftMargin: 4
                                                                anchors.rightMargin: 4
                                                                height: 12
                                                                text: root.displayEventName(eventData.name,
                                                                                            eventData.fontSize)
                                                                color: eventItem.dimmed ? "#757575" : eventData.textColor
                                                                font.pixelSize: Math.min(eventData.fontSize, 11)
                                                                elide: Text.ElideRight
                                                            }

                                                            // 底行操作图标：齿轮打开事件属性，复制生成同队列事件副本。
                                                            Row {
                                                                objectName: "eventActions-" + eventData.id
                                                                anchors.left: parent.left
                                                                anchors.bottom: parent.bottom
                                                                anchors.leftMargin: 4
                                                                anchors.bottomMargin: 1
                                                                spacing: 6
                                                                z: 2

                                                                Item {
                                                                    objectName: "eventSettingsButton-" + eventData.id
                                                                    width: 16
                                                                    height: 16

                                                                    Canvas {
                                                                        anchors.centerIn: parent
                                                                        width: 13
                                                                        height: 13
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
                                                                            ctx.fillStyle = "#5C6BC0"
                                                                            ctx.fill()
                                                                            ctx.globalCompositeOperation = "destination-out"
                                                                            ctx.beginPath()
                                                                            ctx.arc(cx, cy, width * 0.18, 0, Math.PI * 2)
                                                                            ctx.fill()
                                                                            ctx.globalCompositeOperation = "source-over"
                                                                        }
                                                                    }

                                                                    MouseArea {
                                                                        anchors.fill: parent
                                                                        z: 2
                                                                        preventStealing: true
                                                                        enabled: root.controller && !root.controller.running
                                                                        cursorShape: Qt.PointingHandCursor
                                                                        onClicked: function () {
                                                                            if (root.eventPropertiesWindow)
                                                                                root.eventPropertiesWindow.showFor(queueId,
                                                                                                              eventData.id,
                                                                                                              eventData.typeId)
                                                                        }
                                                                    }
                                                                }

                                                                Item {
                                                                    objectName: "eventCopyButton-" + eventData.id
                                                                    width: 16
                                                                    height: 16

                                                                    Canvas {
                                                                        anchors.centerIn: parent
                                                                        width: 13
                                                                        height: 13
                                                                        onPaint: {
                                                                            const ctx = getContext("2d")
                                                                            ctx.reset()
                                                                            ctx.strokeStyle = "#5C6BC0"
                                                                            ctx.lineWidth = 1.4
                                                                            ctx.strokeRect(1.5, 1.5, width - 5, height - 5)
                                                                            ctx.strokeRect(4, 4, width - 5, height - 5)
                                                                        }
                                                                    }

                                                                    MouseArea {
                                                                        anchors.fill: parent
                                                                        z: 2
                                                                        preventStealing: true
                                                                        enabled: root.controller && !root.controller.running
                                                                        cursorShape: Qt.PointingHandCursor
                                                                        onClicked: function () {
                                                                            if (root.controller)
                                                                                root.controller.copyEvent(queueId,
                                                                                                          eventData.id)
                                                                        }
                                                                    }
                                                                }
                                                            }

                                                            MouseArea {
                                                                anchors.fill: parent
                                                                drag.target: parent
                                                                drag.axis: Drag.XAxis
                                                                drag.minimumX: 0
                                                                drag.maximumX: eventItem.maxX
                                                                preventStealing: true
                                                                enabled: root.controller && !root.controller.running
                                                                onPressed: function (mouse) {
                                                                    root.selectEvent(queueId, eventData.id)
                                                                    eventItem.startX = eventItem.x
                                                                }
                                                                onDoubleClicked: function () {
                                                                    if (root.eventPropertiesWindow)
                                                                        root.eventPropertiesWindow.showFor(queueId,
                                                                                                      eventData.id,
                                                                                                      eventData.typeId)
                                                                }
                                                                onReleased: function () {
                                                                    if (!root.controller)
                                                                        return
                                                                    const ppm = root.controller.timeline.pixelsPerMinute
                                                                    if (ppm <= 0)
                                                                        return
                                                                    // 释放时再夹一次边界，避免拖动过程中越过轨道两端。
                                                                    const boundedX = Math.max(0,
                                                                        Math.min(eventItem.x, eventItem.maxX))
                                                                    // 开了约束就把事件夹进表演区间（按绝对时刻算）。
                                                                    eventItem.x = boundedX
                                                                    const ms = root.absoluteToRelativeMs(
                                                                        root.constrainAbsoluteMs(
                                                                            boundedX / ppm * 60000))
                                                                    root.controller.setEventProperties(queueId,
                                                                                                       eventData.id,
                                                                                                       { "timeMs": ms })
                                                                }
                                                            }

                                                            // 事件使能状态只用卡片灰显表示，切换在事件属性窗口中完成。
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                // 队列卡片数量不限，内容高度可能超出视图，右侧常驻垂直滚动条。
                ScrollBar {
                    id: verticalBar
                    objectName: "queueVerticalScrollBar"
                    orientation: Qt.Vertical
                    policy: ScrollBar.AlwaysOn
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 12

                    // ScrollBar 未公开 flickable 属性，这里与队列视图手动联动。
                    readonly property real maxScroll: Math.max(0, flick.contentHeight - flick.height)

                    size: flick.contentHeight > 0 ? Math.min(1, flick.height / flick.contentHeight) : 1

                    function syncFromView() {
                        const target = maxScroll > 0 ? flick.contentY / maxScroll : 0
                        if (Math.abs(position - target) > 0.0001)
                            position = target
                    }

                    onPositionChanged: {
                        const target = position * maxScroll
                        if (Math.abs(flick.contentY - target) > 0.5)
                            flick.contentY = target
                    }

                    Connections {
                        target: flick
                        function onContentYChanged() { verticalBar.syncFromView() }
                        function onContentHeightChanged() { verticalBar.syncFromView() }
                        function onHeightChanged() { verticalBar.syncFromView() }
                    }
                }
            }


                // 底部滑动条只滚动事件轨道内容，不影响整行队列卡片的显示位置。
                // 与时间轴刻度下方的滑动条完全同款（同样的自绘结构、手柄宽度算法与配色）：
                // 原生 ScrollBar 在不同平台风格下外观差异很大，两个滑块看着对不上。
                Item {
                    id: horizontalBar
                    objectName: "queueHorizontalScrollBar"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 20
                    // 滑轨起点与事件轨道、时间轴刻度区对齐：
                    // 卡片左边距 8 + 左侧信息栏 142 = 150，与时间轴的刻度区同宽。
                    // 否则同样的比例会落在不同的屏幕位置，两个滑块看起来对不上。
                    Layout.leftMargin: root.leftPanelWidth + 8

                    // 位置：事件轨道视口在轨道全部内容里的比例（0 = 最左，1 = 最右）。
                    property real position: 0
                    // 手柄宽度：与时间轴滑动条同一算法（按可视窗口占全部内容的比例）。
                    readonly property real handleWidth: Math.max(24, width * root.timelineVisibleRatio)

                    // 滑轨
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        height: 4
                        radius: 2
                        color: "#E0E0E0"
                    }

                    // 手柄：位置与时间轴滑动条的手柄一一对应。
                    Rectangle {
                        id: barHandle
                        objectName: "queueHorizontalScrollHandle"
                        width: horizontalBar.handleWidth
                        height: 12
                        radius: 3
                        color: "#1565C0"
                        anchors.verticalCenter: parent.verticalCenter
                        x: horizontalBar.position * (horizontalBar.width - width)
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onPressed: function (mouse) { applyAt(mouse.x) }
                        onPositionChanged: function (mouse) {
                            if (pressed)
                                applyAt(mouse.x)
                        }
                        function applyAt(x) {
                            const total = horizontalBar.width - horizontalBar.handleWidth
                            const ratio = total > 0
                                        ? Math.max(0, Math.min(1, (x - horizontalBar.handleWidth / 2) / total))
                                        : 0
                            horizontalBar.position = ratio
                        }
                    }

                    function syncFromView() {
                        const target = root.trackRatio
                        if (Math.abs(position - target) > 0.0001)
                            position = target
                    }

                    onPositionChanged: {
                        root.setTrackX(position * root.maxTrackScroll, true)
                    }

                    Connections {
                        target: root
                        function onTrackXChanged() { horizontalBar.syncFromView() }
                        function onTrackContentWidthChanged() { horizontalBar.syncFromView() }
                        function onEventViewportWidthChanged() { horizontalBar.syncFromView() }
                    }
                }
            }


        }
    }
}