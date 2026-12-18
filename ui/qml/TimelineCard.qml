import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "timelineCard"
    property var controller: null
    property real gutterWidth: 150
    property real minGutterWidth: 150
    // 刻度区（进度条下方的时间刻度）高度为默认值的一半：40 + 34 + 48 + 20 + 6。
    property real timelineHeight: 148
    property real minTimelineHeight: 148
    property real splitterSize: 6
    Layout.preferredHeight: timelineHeight
    Layout.minimumHeight: minTimelineHeight
    color: "#FFFFFF"
    border.color: "#E0E0E0"
    implicitHeight: timelineHeight

    // 演出当前时刻（毫秒）。时间轴卡片自己不计时：只预留时间输入接口，
    // 由外部（主窗口）把演出时钟的时间喂进来，只有开始表演后这个值才会走动。
    property double currentTimeMs: 0
    // 上一刻的运行状态：只在"开始表演"的那一刻把视口移动到当前演出时间。
    property bool lastRunning: false

    // 表演开始时间（当天 0 点起的毫秒）：时间轴是整天 24 小时制，
    // 演出时刻要加上它才是轴上的绝对时刻（19:30 开始 → 箭头落在 19:30 处）。
    property double showStartMs: {
        const timeline = root.controller ? root.controller.timeline : null
        return timeline ? timeline.showStartMs : 0
    }
    // 表演结束时间（当天 0 点起的毫秒，-1 表示未设置）：演出区间终点。
    property double showEndMs: {
        const timeline = root.controller ? root.controller.timeline : null
        return timeline ? timeline.showEndMs : -1
    }
    // 轴上的绝对时刻：演出时钟 + 表演开始时间。
    property double absoluteTimeMs: root.currentTimeMs + root.showStartMs
    // 上次对齐到的表演开始时间：变了才重新对齐视口。
    property double lastAlignedShowStartMs: -1

    // 时间输入接口：外部既可以直接写属性，也可以调用该函数写入。
    function setCurrentTime(ms: double) {
        root.currentTimeMs = ms
    }

    // 视口（刻度区）在时间轴上的位置：内容起点时刻与视口左边缘时刻。
    // 位置滑块与刻度下方的滑动条都用它们表示"刻度在视口中的位置"。
    property double contentStartMs: {
        const timeline = root.controller ? root.controller.timeline : null
        if (!timeline || timeline.pixelsPerMinute <= 0)
            return 0
        return timeline.windowStartMs - ruler.leftMargin / timeline.pixelsPerMinute * 60000
    }
    property double contentSpanMs: {
        const timeline = root.controller ? root.controller.timeline : null
        if (!timeline || timeline.pixelsPerMinute <= 0)
            return 1
        return root.timeContentWidthPx / timeline.pixelsPerMinute * 60000
    }
    property double viewportSpanMs: {
        const timeline = root.controller ? root.controller.timeline : null
        if (!timeline || timeline.pixelsPerMinute <= 0)
            return 1
        return flick.width / timeline.pixelsPerMinute * 60000
    }
    // 视口左边缘对应的时刻。
    property double viewportMs: {
        const timeline = root.controller ? root.controller.timeline : null
        if (!timeline || timeline.pixelsPerMinute <= 0)
            return 0
        return contentStartMs + flick.contentX / timeline.pixelsPerMinute * 60000
    }
    // 时间轴窗口起点：第一根刻度（当前视图的 00:00）所在时刻。
    property double windowStartMs: {
        const timeline = root.controller ? root.controller.timeline : null
        return timeline ? timeline.windowStartMs : 0
    }
    // 刻度时间内容的像素宽度（不含左右留白）。
    property real timeContentWidthPx: {
        const timeline = root.controller ? root.controller.timeline : null
        return timeline ? timeline.contentWidthPx : 0
    }
    // 可滚动范围：最左侧停在第一根刻度（00:00）上，最右侧停在最后一根刻度（当天末尾）上，
    // 两端都不能再往外走。
    property real minContentX: ruler.leftMargin
    property real maxContentX: Math.max(ruler.leftMargin,
                                         ruler.leftMargin + root.timeContentWidthPx - flick.width)

    // 视口右边缘在最右滚动位置对应的时刻：最后一根刻度所在的时刻。
    property double viewportEndMs: windowStartMs + contentSpanMs - viewportSpanMs
    // 视口左边缘能移动到的最右时刻：位置滑块的量程上限用它。
    // 与 viewportEndMs 等价，但写成「左缘」更直观——滑块的值本来就是视口左缘的时刻，
    // 量程上限也用左缘，两者才是同一把尺子。
    property double viewportMaxMs: {
        const timeline = root.controller ? root.controller.timeline : null
        if (!timeline || timeline.pixelsPerMinute <= 0)
            return root.windowStartMs
        return contentStartMs + root.maxContentX / timeline.pixelsPerMinute * 60000
    }
    // 视口在可滚动范围内的比例（0 = 最左刻度，1 = 最右刻度）。
    // 队列面板底部的滑块与这里按同一比例联动，不转换事件卡片的相对时间坐标。
    readonly property real viewportRatio: {
        const span = Math.max(1, root.maxContentX - root.minContentX)
        return Math.max(0, Math.min(1, (flick.contentX - root.minContentX) / span))
    }
    // 按视口比例滚动时间轴（队列底部滑块反向联动时调用）。
    function scrollViewportToRatio(ratio) {
        const clamped = Math.max(0, Math.min(1, ratio))
        flick.contentX = root.minContentX
                         + clamped * (root.maxContentX - root.minContentX)
    }
    // 视口左缘相对内容起点（00:00）的像素偏移：
    // 与队列事件轨道同一套像素坐标，两个滑块才能一一对应。
    readonly property real viewportOffsetPx: flick.contentX - root.minContentX
    // 按像素偏移滚动时间轴（队列底部滑块联动时调用）。
    function scrollViewportToOffsetPx(px) {
        flick.contentX = Math.max(root.minContentX,
                                  Math.min(root.maxContentX,
                                           root.minContentX + px))
    }

    // 把视口滚动到指定时刻（拖动位置滑块或刻度下方滑动条时调用）。
    function scrollViewportTo(ms) {
        if (!root.controller)
            return
        const ppm = root.controller.timeline.pixelsPerMinute
        if (ppm <= 0)
            return
        const offset = (ms - contentStartMs) / 60000.0 * ppm
        flick.contentX = Math.max(minContentX, Math.min(maxContentX, offset))
    }

    // 把视口滚到当前演出时间所在的位置：表演开始时调用一次。
    function scrollToCurrent() {
        if (!root.controller)
            return
        const ppm = root.controller.timeline.pixelsPerMinute
        if (ppm <= 0 || flick.width <= 0)
            return
        const x = (root.absoluteTimeMs - root.contentStartMs) / 60000.0 * ppm
        flick.contentX = Math.max(minContentX, Math.min(maxContentX,
                                                       x - flick.width * 0.5))
    }

    // 开演前对齐：项目设了表演开始时间就把视口滚过去，
    // 队列事件轨道与时间轴同一套绝对坐标，随视口一起到位。
    // 只在表演开始时间变化时滚一次，不打断用户手动滚动。
    function alignToShowStart() {
        if (!root.controller)
            return
        const start = root.showStartMs
        if (start < 0 || start === root.lastAlignedShowStartMs)
            return
        root.lastAlignedShowStartMs = start
        root.scrollToCurrent()
    }

    // 缩放步进：左右三角按钮每次调整 0.1 倍。
    function stepZoom(delta) {
        if (!root.controller)
            return
        const range = root.controller.zoomRange
        const current = root.controller.timeline.zoom
        let next = Math.round((current + delta) * 10) / 10
        if (next < range.min)
            next = range.min
        if (next > range.max)
            next = range.max
        if (Math.abs(next - current) > 0.001)
            root.controller.setZoom(next)
    }

    // 初始视口停在左锚点：第一根刻度（00:00）贴在视口左边缘，与两端锚定一致。
    // 之后视口位置完全由用户控制，只有开始表演时才会移动到当前演出时间。
    Component.onCompleted: flick.contentX = root.minContentX

    // 演出开始（运行状态由未运行变为运行）时，把视口移动到当前演出时间所在的位置。
    // 停止后不再自动定位，之后视口位置完全由用户控制。
    Connections {
        target: root.controller
        function onStatusChanged() {
            if (!root.controller)
                return
            const running = root.controller.running
            if (running && !root.lastRunning)
                root.scrollToCurrent()
            root.lastRunning = running
        }
    }

    // 时间轴状态变化时同步位置滑块，保证拖动定位等操作即时生效。
    Connections {
        target: root.controller
        function onTimelineChanged() {
            positionSlider.syncViewport()
            // 项目设了表演开始时间就把视口对齐过去（队列事件轨道随之一起到位）。
            root.alignToShowStart()
        }
    }

    // 1. 顶部标签工具栏
    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 40
        color: "#F7F7F7"
        border.color: "#E0E0E0"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 10

            Text { text: qsTr("时间轴"); font.bold: true; color: "#222222" }

            ComboBox {
                id: modeCombo
                objectName: "timelineModeCombo"
                Layout.preferredWidth: 110
                enabled: root.controller && !root.controller.running
                model: root.controller ? root.controller.timelineModes() : []
                onActivated: function (index) {
                    if (root.controller)
                        root.controller.setTimelineMode(model[index])
                }
                Component.onCompleted: syncMode()
                Connections {
                    target: root.controller
                    function onTimelineChanged() { modeCombo.syncMode() }
                }
                function syncMode() {
                    if (!root.controller)
                        return
                    const idx = root.controller.timelineModes().indexOf(root.controller.timeline.mode)
                    if (idx >= 0 && currentIndex !== idx)
                        currentIndex = idx
                }
            }

            // 回到起点：演出时钟归零，红色箭头落回表演开始时间。
            Button {
                id: returnToStartButton
                objectName: "returnToStartButton"
                text: qsTr("回到起点")
                Layout.preferredWidth: 68
                Layout.preferredHeight: 26
                padding: 0
                font.pixelSize: 10
                enabled: root.controller
                onClicked: function () {
                    if (root.controller)
                        root.controller.seek(0)
                }
            }

            Text { text: qsTr("缩放"); color: "#555555" }
            // 缩小：向左三角按钮，每次 0.1 倍
            Button {
                id: zoomOutButton
                objectName: "timelineZoomOutButton"
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                padding: 0
                text: "◀"
                font.pixelSize: 9
                enabled: root.controller && !root.controller.running
                         && root.controller.timeline.zoom > root.controller.zoomRange.min + 0.001
                onClicked: root.stepZoom(-0.1)
            }
            Slider {
                id: zoomSlider
                objectName: "timelineZoomSlider"
                Layout.preferredWidth: 140
                Layout.preferredHeight: 24
                enabled: root.controller && !root.controller.running
                from: root.controller ? root.controller.zoomRange.min : 1
                to: root.controller ? root.controller.zoomRange.max : 20
                stepSize: 0.1
                // 拖动过程中节流：刻度重建较重，频繁重建会让界面卡住。
                onMoved: zoomApplyTimer.restart()
                onPressedChanged: {
                    if (!pressed && root.controller)
                        root.controller.setZoom(value)
                }
                // 缩放值用命令式同步而非属性绑定：用户拖动会打断绑定，
                // 绑定一旦失效，外部修改缩放时滑块就不会再跟随。
                Component.onCompleted: syncZoom()
                Connections {
                    target: root.controller
                    function onTimelineChanged() { zoomSlider.syncZoom() }
                }
                function syncZoom() {
                    if (!root.controller || zoomSlider.pressed)
                        return
                    const zoom = root.controller.timeline.zoom
                    if (Math.abs(zoomSlider.value - zoom) > 0.001)
                        zoomSlider.value = zoom
                }
            }
            // 放大：向右三角按钮，每次 0.1 倍
            Button {
                id: zoomInButton
                objectName: "timelineZoomInButton"
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                padding: 0
                text: "▶"
                font.pixelSize: 9
                enabled: root.controller && !root.controller.running
                         && root.controller.timeline.zoom < root.controller.zoomRange.max - 0.001
                onClicked: root.stepZoom(0.1)
            }
            Text {
                objectName: "timelineZoomValue"
                text: root.controller ? root.controller.timeline.zoom.toFixed(1) + "x" : "1.0x"
                color: "#555555"
            }

            // 缩放节流定时器：拖动停止 60ms 后才真正应用缩放。
            Timer {
                id: zoomApplyTimer
                interval: 60
                onTriggered: {
                    if (root.controller)
                        root.controller.setZoom(zoomSlider.value)
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.minimumWidth: 140

                Text {
                    objectName: "currentTimeLabel"
                    anchors.centerIn: parent
                    // 显示轴上的绝对时刻：演出开始后就是表演开始时间（如 19:30:00.000）。
                    text: root.controller
                          ? root.controller.formatTime(root.absoluteTimeMs)
                          : "00:00:00.000"
                    color: "#1565C0"
                    font.bold: true
                }
            }

            // 位置滑块：显示视口中时间刻度的位置（不是当前时间所在位置），
            // 拖动即可把视口快速移动到目标时刻。
            Text {
                objectName: "timelinePositionCaption"
                text: qsTr("位置")
                color: "#555555"
            }
            Slider {
                id: positionSlider
                objectName: "timelinePositionSlider"
                Layout.preferredWidth: 200
                Layout.preferredHeight: 24
                // 范围 = 视口左缘可以移动到的时刻范围：起点是第一根刻度（00:00），
                // 终点是视口左缘能移动到的最右时刻（与刻度下方的滑动条同一把尺子）。
                from: Math.max(0, root.windowStartMs / 3600000)
                to: Math.max(Math.max(0, root.windowStartMs / 3600000) + 0.001,
                             root.viewportMaxMs / 3600000)
                enabled: to > from
                // 拖动过程中节流：滚动会带动刻度重绘，频繁滚动容易卡顿。
                onMoved: viewportApplyTimer.restart()
                onPressedChanged: {
                    if (!pressed)
                        applyViewport()
                }
                Component.onCompleted: syncViewport()
                Connections {
                    target: root.controller
                    function onTimelineChanged() { positionSlider.syncViewport() }
                }
                // 视口滚动时立刻同步位置滑块：timelineChanged 只在刻度变化时发，
                // 只靠它同步的话，位置滑块会停在旧位置，与队列滑块对不上。
                Connections {
                    target: flick
                    function onContentXChanged() { positionSlider.syncViewport() }
                }
                function applyViewport() {
                    root.scrollViewportTo(positionSlider.value * 3600000)
                }
                // 滑块显示视口位置：命令式同步，拖动时不被打断。
                function syncViewport() {
                    if (!root.controller || positionSlider.pressed)
                        return
                    const hours = root.viewportMs / 3600000
                    if (Math.abs(positionSlider.value - hours) > 0.0005)
                        positionSlider.value = hours
                }
            }

            // 视口滚动节流定时器：拖动停止 60ms 后才真正应用滚动。
            Timer {
                id: viewportApplyTimer
                interval: 60
                onTriggered: positionSlider.applyViewport()
            }
        }
    }

    // 底部高度分割条：往下拖动增加时间轴高度，最小 minTimelineHeight。
    Rectangle {
        id: heightSplitter
        objectName: "timelineHeightSplitter"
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
                startHeight = root.timelineHeight
            }
            onPositionChanged: function (mouse) {
                if (!pressed)
                    return
                const sceneY = heightSplitter.mapToGlobal(Qt.point(mouse.x, mouse.y)).y
                // 往下拖动增加高度，往上拖动减少高度。
                root.timelineHeight = Math.max(root.minTimelineHeight,
                                               startHeight + sceneY - startSceneY)
            }
        }
    }

    // 2/3. 进度 + 刻度：左侧留空，右侧从 00:00:00 起画刻度
    Rectangle {
        id: gutter
        anchors.top: toolbar.bottom
        anchors.bottom: heightSplitter.top
        anchors.left: parent.left
        width: root.gutterWidth
        color: "#FFFFFF"
        border.color: "#EEEEEE"
    }

    Flickable {
        id: flick
        objectName: "timelineFlick"
        anchors.top: toolbar.bottom
        anchors.bottom: positionScrubber.top
        anchors.left: gutter.right
        anchors.right: parent.right
        clip: true
        contentWidth: ruler.width
        contentHeight: ruler.height

        Rectangle {
            id: ruler
            objectName: "timelineRuler"
            anchors.top: parent.top
            anchors.left: parent.left
            property real contentWidthPx: root.controller ? root.controller.timeline.contentWidthPx : 600
            property real pixelsPerMinute: root.controller ? root.controller.timeline.pixelsPerMinute : 2
            property real windowStartMs: root.controller ? root.controller.timeline.windowStartMs : 0
            // 内容左侧留白：最左侧的标签也能居中显示在刻度上而不被裁切。
            property real leftMargin: 48
            // 演出当前时刻在内容中的真实位置：不能用被窗口裁剪过的进度比例，
            // 否则当前时刻离开可视窗口后，红色箭头会停在窗口边缘而不是时刻所在处。
            // 用的是绝对时刻（演出时刻 + 表演开始时间），时间轴是整天 24 小时制。
            property real currentTimeX: {
                const timeline = root.controller ? root.controller.timeline : null
                if (!timeline)
                    return 0
                return (root.absoluteTimeMs - timeline.windowStartMs) / 60000.0
                       * timeline.pixelsPerMinute
            }
            // 表演开始时间在内容中的位置：红色进度条从这里开始。
            property real showStartX: {
                const timeline = root.controller ? root.controller.timeline : null
                if (!timeline)
                    return 0
                return (root.showStartMs - timeline.windowStartMs) / 60000.0
                       * timeline.pixelsPerMinute
            }
            // 表演结束时间在内容中的位置：演出区间的终点。
            property real showEndX: {
                const timeline = root.controller ? root.controller.timeline : null
                if (!timeline)
                    return 0
                if (root.showEndMs < 0)
                    return contentWidthPx
                return (root.showEndMs - timeline.windowStartMs) / 60000.0
                       * timeline.pixelsPerMinute
            }
            // 进度条区间：起点是表演开始时间，终点是当前时刻（不超过表演结束时间）。
            readonly property real progressFromPx: Math.max(0, Math.min(showStartX, contentWidthPx))
            readonly property real progressToPx: Math.max(progressFromPx,
                                                         Math.min(showEndX, currentTimeX))
            // 表演区间：从表演开始时间到结束时间（结束时间未设置时画到当天末尾）。
            readonly property real rangeFromPx: Math.max(0, Math.min(showStartX, contentWidthPx))
            readonly property real rangeToPx: Math.max(rangeFromPx,
                                                        Math.min(showEndX, contentWidthPx))
            width: Math.max(800, contentWidthPx + 60 + leftMargin)
            height: flick.height
            color: root.controller ? root.controller.timeline.background : "#FFFFFF"

            // 中部进度条与当前时间小三角
            Item {
                id: progressArea
                objectName: "progressArea"
                anchors.top: parent.top
                anchors.left: parent.left
                width: ruler.width
                height: 34

                // 表演时间段的着色区域：从表演开始时间到结束时间，
                // 加载项目或修改这两个属性后由 showStartX/showEndX 自动更新。
                Rectangle {
                    objectName: "timelineShowRange"
                    x: ruler.leftMargin + ruler.rangeFromPx
                    y: 0
                    width: Math.max(0, ruler.rangeToPx - ruler.rangeFromPx)
                    height: progressArea.height
                    color: "#FFE0E0"
                }
                Rectangle {
                    x: ruler.leftMargin
                    y: 24
                    width: ruler.contentWidthPx
                    height: 2
                    color: "#E0E0E0"
                }
                Rectangle {
                    objectName: "timelineShowProgress"
                    x: ruler.leftMargin + ruler.progressFromPx
                    y: 24
                    width: Math.max(0, ruler.progressToPx - ruler.progressFromPx)
                    height: 2
                    color: "#E53935"
                }
                Canvas {
                    id: currentMarker
                    objectName: "timelineCurrentMarker"
                    x: ruler.currentTimeX - 7 + ruler.leftMargin
                    y: 12
                    width: 14
                    height: 12
                    onPaint: function () {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.fillStyle = "#E53935"
                        ctx.beginPath()
                        ctx.moveTo(0, 0)
                        ctx.lineTo(width, 0)
                        ctx.lineTo(width / 2, height)
                        ctx.closePath()
                        ctx.fill()
                    }
                    onXChanged: function () { requestPaint() }
                    Component.onCompleted: requestPaint()
                }
            }

            // 底部刻度：1秒 / 5秒 / 分钟 / 5分钟 / 小时
            Item {
                id: tickArea
                objectName: "tickArea"
                anchors.top: progressArea.bottom
                anchors.left: parent.left
                width: ruler.width
                height: ruler.height - progressArea.height

                Rectangle {
                    x: ruler.leftMargin
                    y: parent.height - 1
                    width: ruler.contentWidthPx
                    height: 1
                    color: "#BDBDBD"
                }

                Repeater {
                    objectName: "ticksRepeater"
                    model: root.controller ? root.controller.ticks : []
                    delegate: Item {
                        property var tickData: modelData
                        x: tickData.positionPx + ruler.leftMargin
                        y: 0
                        width: 1
                        height: tickArea.height

                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 1
                            width: tickData.widthPx
                            height: tickData.lengthPx
                            color: tickData.color
                        }
                    }
                }

                // 刻度文字单独绘制：只有带标签的刻度才创建文本元素，
                // 避免每个刻度都额外生成一个文本对象拖慢缩放。
                Repeater {
                    objectName: "tickLabelsRepeater"
                    model: root.controller ? root.controller.tickLabels : []
                    delegate: Item {
                        property var labelData: modelData
                        x: labelData.positionPx + ruler.leftMargin
                        y: 0
                        width: 1
                        height: tickArea.height
                        Text {
                            // 标签居中卡在刻度上（左侧已有留白，不会被裁切）。
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: labelData.lengthPx + 4
                            text: labelData.label
                            color: labelData.color
                            font.pixelSize: labelData.fontSize
                        }
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: function (mouse) {
                    if (!root.controller)
                        return
                    // 点到的是轴上的绝对时刻，转换成相对表演起点的演出时间码再定位。
                    const ms = ruler.windowStartMs
                               + (mouse.x - ruler.leftMargin) / ruler.pixelsPerMinute * 60000
                    root.controller.seek(Math.max(0, ms - root.showStartMs))
                    // 演出时刻由外部推给卡片，seek 之后视图模型会同步更新并推送新时刻。
                }
            }
        }
    }

    // 时间刻度下方的滑动条：拖动滑块可以快速定位时间位置。
    Rectangle {
        id: positionScrubber
        objectName: "timelinePositionScrubber"
        anchors.left: gutter.right
        anchors.right: parent.right
        anchors.bottom: heightSplitter.top
        height: 20
        color: "#FAFAFA"

        // 手柄宽度按视口占整条刻度的比例显示，位置表示视口在刻度上的滚动位置。
        property real handleWidth: {
            const total = root.contentSpanMs
            return Math.max(24, width * Math.min(1, root.viewportSpanMs / total))
        }
        // 滚动比例以"第一根刻度在最左"为起点：手柄在最左即表示视口停在 00:00 刻度上。
        property real ratio: root.viewportRatio

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: 4
            radius: 2
            color: "#E0E0E0"
        }

        Rectangle {
            id: scrubberHandle
            objectName: "timelinePositionHandle"
            width: positionScrubber.handleWidth
            height: 12
            radius: 3
            color: "#1565C0"
            anchors.verticalCenter: parent.verticalCenter
            x: positionScrubber.ratio * (positionScrubber.width - positionScrubber.handleWidth)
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
                const total = positionScrubber.width - positionScrubber.handleWidth
                const ratio = total > 0
                            ? Math.max(0, Math.min(1, (x - positionScrubber.handleWidth / 2) / total))
                            : 0
                // 滚动范围与刻度对齐：最左是第一根刻度，最右是最后一根刻度。
                flick.contentX = root.minContentX
                                 + ratio * (root.maxContentX - root.minContentX)
            }
        }
    }

    // 左侧空白栏宽度分割条：左右拖动改变 gutterWidth，最小 minGutterWidth。
    Rectangle {
        id: gutterSplitter
        objectName: "timelineGutterSplitter"
        x: root.gutterWidth - 2
        anchors.top: toolbar.bottom
        anchors.bottom: heightSplitter.top
        width: 4
        color: "#D0D0D0"
        z: 4

        Rectangle {
            width: 2
            height: 32
            anchors.centerIn: parent
            color: "#757575"
            radius: 1
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SplitHCursor
            property real startSceneX: 0
            property real startWidth: 0
            onPressed: function (mouse) {
                startSceneX = gutterSplitter.mapToGlobal(Qt.point(mouse.x, mouse.y)).x
                startWidth = root.gutterWidth
            }
            onPositionChanged: function (mouse) {
                if (!pressed)
                    return
                const sceneX = gutterSplitter.mapToGlobal(Qt.point(mouse.x, mouse.y)).x
                const maxWidth = Math.max(root.minGutterWidth, root.width - 200)
                root.gutterWidth = Math.max(root.minGutterWidth,
                                            Math.min(maxWidth, startWidth + sceneX - startSceneX))
            }
        }
    }
}
