import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 事件卡片库（独立弹窗）：按事件分类分页签，每个页签列出该分类下的事件卡片。
 * 卡片可从本窗口拖到主界面的队列轨道上。
 */
Window {
    id: root
    objectName: "eventPaletteWindow"
    title: qsTr("事件卡片库")
    // 启动时不显示：需要时从菜单「事件 → 事件卡片库」或顶栏「事件卡片」按钮打开。
    visible: false
    width: 380
    height: 520
    minimumWidth: 240
    minimumHeight: 240
    color: "#FFFFFF"

    property var controller: null
    property var categories: []
    property var currentItems: []
    property int currentCategoryIndex: 0
    property string currentCategoryKey: ""
    readonly property string fallbackCategory: qsTr("其它")

    function categoryKeyOf(item) {
        if (!item)
            return root.fallbackCategory
        const key = item.category !== undefined ? item.category : ""
        return key !== "" ? key : root.fallbackCategory
    }

    // 按分类归组调色板，得到 [{ key, title, items }]
    function refreshCategories() {
        const palette = root.controller ? root.controller.palette : []
        const order = []
        const buckets = ({})
        for (let i = 0; i < palette.length; ++i) {
            const item = palette[i]
            const key = root.categoryKeyOf(item)
            if (!Object.prototype.hasOwnProperty.call(buckets, key)) {
                buckets[key] = []
                order.push(key)
            }
            buckets[key].push(item)
        }
        const result = []
        for (let i = 0; i < order.length; ++i)
            result.push({ "key": order[i], "title": order[i], "items": buckets[order[i]] })
        root.categories = result
        const keep = Math.min(root.currentCategoryIndex, result.length - 1)
        root.setCategoryIndex(keep >= 0 ? keep : 0)
    }

    // 切换分类页签：当前页显示该分类下的事件卡片。
    function setCategoryIndex(index) {
        if (index < 0 || index >= root.categories.length)
            return
        root.currentCategoryIndex = index
        root.currentCategoryKey = root.categories[index].key
        root.currentItems = root.categories[index].items
    }

    function setCategoryKey(key) {
        for (let i = 0; i < root.categories.length; ++i) {
            if (root.categories[i].key === key) {
                root.setCategoryIndex(i)
                return
            }
        }
    }

    function toggleVisible() {
        if (root.visible) {
            root.hide()
            return
        }
        root.show()
        root.raise()
        root.requestActivate()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("事件卡片库"); font.bold: true; color: "#222222" }
            Item { Layout.fillWidth: true }
            Text { text: qsTr("拖拽卡片到队列轨道"); color: "#666666"; font.pixelSize: 11 }
        }

        // 分类页签：每个页签对应一个事件分类
        Rectangle {
            id: tabStrip
            objectName: "eventCategoryTabs"
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: "#F5F5F5"
            border.color: "#E0E0E0"
            radius: 4
            clip: true

            Flickable {
                id: tabFlick
                anchors.fill: parent
                anchors.leftMargin: 4
                anchors.rightMargin: 4
                anchors.topMargin: 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                contentWidth: tabRow.width
                contentHeight: tabRow.height

                Row {
                    id: tabRow
                    height: tabFlick.height
                    spacing: 2

                    Repeater {
                        id: categoryTabRepeater
                        objectName: "eventCategoryTabRepeater"
                        model: root.categories
                        delegate: TabButton {
                            id: categoryTab
                            objectName: "eventCategoryTab-" + modelData.key
                            text: modelData.title
                            height: tabFlick.height
                            implicitHeight: tabFlick.height
                            leftPadding: 8
                            rightPadding: 8
                            onClicked: root.setCategoryKey(modelData.key)
                            background: Rectangle {
                                color: modelData.key === root.currentCategoryKey ? "#FFFFFF"
                                                                               : "transparent"
                                border.color: "#D0D0D0"
                                radius: 3
                            }
                            // 未加入 TabBar 时默认文字取 brightText（浅色不可读），此处显式配色。
                            contentItem: Text {
                                text: categoryTab.text
                                color: modelData.key === root.currentCategoryKey ? "#222222"
                                                                               : "#555555"
                                font.pixelSize: 12
                                font.bold: modelData.key === root.currentCategoryKey
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

        // 当前分类的事件卡片
        Flickable {
            id: pageFlick
            objectName: "eventCategoryPage"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: cardColumn.width
            contentHeight: cardColumn.implicitHeight + 8

            ColumnLayout {
                id: cardColumn
                width: pageFlick.width
                spacing: 6

                Repeater {
                    id: paletteCardRepeater
                    objectName: "paletteCardRepeater"
                    model: root.currentItems
                    delegate: Rectangle {
                        id: paletteItem
                        objectName: "paletteItem-" + typeData.typeId
                        property var typeData: modelData
                        Layout.fillWidth: true
                        height: 54
                        color: "#FFFFFF"
                        border.color: "#DDDDDD"
                        radius: 4
                        Drag.active: dragArea.drag.active
                        Drag.hotSpot.x: 20
                        Drag.hotSpot.y: 20
                        Drag.keys: ["eventType"]
                        Drag.mimeData: ({ "eventType": typeData.typeId })

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 6
                            color: typeData.color
                        }
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.margins: 4
                            spacing: 2
                            Text {
                                text: typeData.name
                                font.bold: true
                                color: "#222222"
                                elide: Text.ElideRight
                            }
                            Text {
                                text: typeData.typeId + (typeData.pluginId ? " · 插件" : "")
                                color: "#888888"
                                font.pixelSize: 10
                                elide: Text.ElideRight
                            }
                        }
                        MouseArea {
                            id: dragArea
                            anchors.fill: parent
                            drag.target: parent
                            drag.axis: Drag.XAndYAxis
                            enabled: root.controller && !root.controller.running
                            /** 按下时的行位置：拖动结束后按它恢复。 */
                            property real originY: 0
                            onPressed: function (mouse) {
                                dragArea.originY = parent.y
                            }
                            onReleased: function () {
                                // 拖动结束：卡片回到原来的行。
                                // parent.y 是布局按顺序算出来的，必须按按下时的值恢复：
                                // 直接置 0 会让卡片跳到第一行，原位置还留下空档。
                                parent.y = dragArea.originY
                                parent.x = 0
                            }
                        }
                    }
                }
            }
        }
    }

    onControllerChanged: root.refreshCategories()

    Connections {
        target: root.controller
        function onPaletteChanged() { root.refreshCategories() }
    }

    Component.onCompleted: root.refreshCategories()
}
