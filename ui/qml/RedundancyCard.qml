import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 热备（主从机）卡片：放在项目卡片上方，直接编辑并即时生效。
 * 参数写在程序配置文件里（与具体项目无关），下次启动按同样的模式与监听地址进入。
 */
Rectangle {
    id: root
    objectName: "redundancyCard"
    property var controller: null
    /** 顶部一行显示的当前时间（由主窗口的定时器刷新）。 */
    property string wallClockText: ""
    /** 顶部一行显示的错误提示。 */
    property string errorText: ""

    // 卡片高度由内容决定：列布局算出两行表单的实际高度。
    implicitHeight: column.implicitHeight + 8
    Layout.preferredHeight: implicitHeight
    Layout.minimumHeight: implicitHeight
    radius: 4
    color: "#FFFFFF"
    border.color: "#E0E0E0"

    // 表单值：与后端配置一一对应，改动后由 apply() 提交。
    property bool enabledValue: false
    property string modeValue: "master"
    property string nodeIdValue: "A"
    property int priorityValue: 1
    property string listenIpValue: "0.0.0.0"
    property int listenPortValue: 19010
    property string peerIpValue: "127.0.0.1"
    property int peerPortValue: 19010
    /** 判定主机失联：连续丢失多少次心跳（心跳每秒一次）。 */
    property int lostThresholdValue: 3
    // 回填标记：读配置时不触发提交，避免刚打开就重写文件。
    // 初值为 true：组件创建期间 SpinBox 会把 value 重置为 from，
    // 那次回调不能当成用户改动把默认值写回配置文件。
    property bool loading: true

    /** 从后端读回当前配置，填进表单。 */
    function loadValues() {
        if (!root.controller) {
            root.loading = false
            return
        }
        const settings = root.controller.redundancySettings()
        root.loading = true
        root.enabledValue = settings.enabled !== undefined ? settings.enabled : false
        root.modeValue = settings.mode === "slave" ? "slave" : "master"
        root.nodeIdValue = settings.nodeId !== undefined ? settings.nodeId : "A"
        root.priorityValue = settings.priority !== undefined ? settings.priority : 1
        root.listenIpValue = settings.listenIp !== undefined ? settings.listenIp : "0.0.0.0"
        root.listenPortValue = settings.listenPort !== undefined ? settings.listenPort : 19010
        root.peerIpValue = settings.peerIp !== undefined ? settings.peerIp : "127.0.0.1"
        root.peerPortValue = settings.peerPort !== undefined ? settings.peerPort : 19010
        root.lostThresholdValue = settings.lostThreshold !== undefined ? settings.lostThreshold : 3

        // 属性 → 控件只在这里发生；控件 → 属性靠各自的 onXxx 回调。
        enabledCheck.checked = root.enabledValue
        masterRadio.checked = root.modeValue !== "slave"
        slaveRadio.checked = root.modeValue === "slave"
        nodeIdField.text = root.nodeIdValue
        prioritySpin.value = root.priorityValue
        listenIpField.text = root.listenIpValue
        listenPortSpin.value = root.listenPortValue
        peerIpField.text = root.peerIpValue
        peerPortSpin.value = root.peerPortValue
        lostThresholdSpin.value = root.lostThresholdValue
        // 复位放到下一轮事件循环：SpinBox 钳制触发的回调也在这一轮里。
        Qt.callLater(function () { root.loading = false })
    }
    /** 整份提交：后端校验、应用并写回程序配置文件。 */
    function apply() {
        if (!root.controller || root.loading)
            return false
        // 以控件当前值为准：单选、复选与数值框的改动都要一起生效。
        root.modeValue = slaveRadio.checked ? "slave" : "master"
        root.enabledValue = enabledCheck.checked
        root.nodeIdValue = nodeIdField.text
        root.priorityValue = prioritySpin.value
        root.listenIpValue = listenIpField.text
        root.listenPortValue = listenPortSpin.value
        root.peerIpValue = peerIpField.text
        root.peerPortValue = peerPortSpin.value
        root.lostThresholdValue = lostThresholdSpin.value

        const changes = {
            "enabled": root.enabledValue,
            "mode": root.modeValue,
            "nodeId": root.nodeIdValue,
            "priority": root.priorityValue,
            "listenIp": root.listenIpValue,
            "listenPort": root.listenPortValue,
            "peerIp": root.peerIpValue,
            "peerPort": root.peerPortValue,
            "lostThreshold": root.lostThresholdValue
        }
        const ok = root.controller.setRedundancySettings(changes)
        // 提交失败时（端口被占用等）把表单恢复成后端的实际状态。
        if (!ok)
            root.loadValues()
        return ok
    }
    /**
     * 跟随后端的启动角色：单选框表示的是程序配置项里的启动角色，
     * 运行时接管升主不会改写它（当前角色看状态行）。
     * 回填不写配置文件。
     */
    function syncRoleFromBackend() {
        if (!root.controller)
            return
        const settings = root.controller.redundancySettings()
        const mode = settings.mode === "slave" ? "slave" : "master"
        if (mode === root.modeValue)
            return
        root.loading = true
        root.modeValue = mode
        masterRadio.checked = mode !== "slave"
        slaveRadio.checked = mode === "slave"
        Qt.callLater(function () { root.loading = false })
    }

// 组件全部创建完成后再回填：SpinBox 的 from/to 此时才生效，
    // 否则赋过去的端口会被默认边界钳成 1。
    Component.onCompleted: Qt.callLater(root.loadValues)
    // 后端状态一变就同步角色：从机接管升主后单选框立刻回填。
    Connections {
        target: root.controller
        function onStatusChanged() {
            root.syncRoleFromBackend()
        }
    }
    // 角色跟随：后端自动接管升主后，单选框要回填成新的角色。
    Timer {
        id: roleSyncTimer
        interval: 1000
        repeat: true
        running: true
        onTriggered: root.syncRoleFromBackend()
    }
    // 卡片内容：标题行 + 表单区。列布局按内容算出卡片高度。
    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 4
        spacing: 4

        // 顶部一行：标题、状态、错误提示与当前时间。
        Rectangle {
            id: header
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            color: "#F7F7F7"
            radius: 4
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: "#E0E0E0"
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 6
                Text { text: qsTr("主从机热备"); font.bold: true; color: "#222222"; font.pixelSize: 11 }
                Text {
                    objectName: "redundancyStatusText"
                    text: root.controller ? root.controller.redundancyStatus : ""
                    color: "#1565C0"
                    font.pixelSize: 10
                }
                Item { Layout.fillWidth: true }
                Text {
                    objectName: "redundancyErrorText"
                    text: root.errorText
                    color: "#C62828"
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.maximumWidth: 260
                }
                Text {
                    objectName: "wallClockText"
                    text: root.wallClockText
                    font.pixelSize: 10
                }
            }
        }

        // 表单区：整份参数排成一行（卡片不够宽时自动折成两行），
        // 按「开关+本机 / 监听 / 对端」分组；同类控件统一尺寸：
        // 标签等宽右对齐，文本框等宽，数值框等宽。
        GridLayout {
            id: body
            objectName: "redundancyBody"
            Layout.fillWidth: true
            // 列数随宽度变化：够宽时 12 个字段组排成一行，窄了折成两行，字段不会被裁掉。
            columns: root.width >= 1060 ? 12 : 6
            columnSpacing: 5
            rowSpacing: 3

            // ---- 第一组：总开关与本机身份 ----
            CheckBox {
                id: enabledCheck
                objectName: "redundancyEnabledCheck"
                text: qsTr("启用热备")
                font.pixelSize: 10
                implicitHeight: 18
                Layout.alignment: Qt.AlignVCenter
                // 用 checkedChanged 而不是 toggled：程序化改 checked 时它一定触发。
                onCheckedChanged: {
                    if (root.loading)
                        return
                    root.enabledValue = checked
                    root.apply()
                }
            }

            // 组间竖线：让「本机 / 监听 / 对端」三组一眼分得开。
            Rectangle {
                Layout.preferredWidth: 1
                Layout.minimumWidth: 1
                Layout.preferredHeight: 14
                Layout.alignment: Qt.AlignVCenter
                color: "#D5D5D5"
            }

            // 启动角色：两个单选按钮同属一组，互斥由 RadioButton 自动处理。
            RowLayout {
                spacing: 6
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("启动角色")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                RadioButton {
                    id: masterRadio
                    objectName: "redundancyMasterRadio"
                    text: qsTr("主机")
                    font.pixelSize: 10
                    implicitHeight: 18
                    // 启动角色由程序配置项决定：程序启动时按它进入热备。
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("程序启动时以主机身份进入：自动监听并下发指令")
                    onCheckedChanged: {
                        if (root.loading || !checked)
                            return
                        root.modeValue = "master"
                        root.apply()
                    }
                }
                RadioButton {
                    id: slaveRadio
                    objectName: "redundancySlaveRadio"
                    text: qsTr("从机")
                    font.pixelSize: 10
                    implicitHeight: 18
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("程序启动时以从机身份进入：待命，主机失联后自动接管")
                    onCheckedChanged: {
                        if (root.loading || !checked)
                            return
                        root.modeValue = "slave"
                        root.apply()
                    }
                }
            }

            // 节点标识：与对端区分是第几台机器。
            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("节点")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                TextField {
                    id: nodeIdField
                    objectName: "redundancyNodeIdField"
                    Layout.preferredWidth: 84
                    Layout.minimumWidth: 34
                    font.pixelSize: 10
                    implicitHeight: 18
                    padding: 2
                    selectByMouse: true
                    onTextChanged: root.nodeIdValue = text
                    // onTextEdited 只在用户输入时触发：程序化回填不会误提交。
                    onTextEdited: root.apply()
                }
            }

            // 优先级：数值大的优先当主机。
            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("优先级")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                SpinBox {
                    id: prioritySpin
                    objectName: "redundancyPrioritySpin"
                    Layout.preferredWidth: 68
                    Layout.minimumWidth: 52
                    font.pixelSize: 10
                    from: 1
                    to: 99
                    editable: true
                    implicitHeight: 18
                    // 数值直接显示原值：不要千分位逗号（19,010 看着像别的数）。
                    textFromValue: function(value, locale) { return String(value) }
                    // 用 onValueModified：只有用户真的改了数值才提交，
                    // 程序化回填与组件初始化不会误写配置文件。
                    onValueModified: {
                        root.priorityValue = value
                        root.apply()
                    }
                }
            }

            // ---- 第二组：本机监听 ----
            Rectangle {
                Layout.preferredWidth: 1
                Layout.minimumWidth: 1
                Layout.preferredHeight: 14
                Layout.alignment: Qt.AlignVCenter
                color: "#D5D5D5"
            }

            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("监听 IP")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                TextField {
                    id: listenIpField
                    objectName: "redundancyListenIpField"
                    Layout.preferredWidth: 84
                    Layout.minimumWidth: 34
                    font.pixelSize: 10
                    implicitHeight: 18
                    padding: 2
                    selectByMouse: true
                    // IP 要等输入完成才提交：边打边提交会把半截地址当成非法地址。
                    onTextChanged: root.listenIpValue = text
                    onTextEdited: root.apply()
                }
            }

            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("端口")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                SpinBox {
                    id: listenPortSpin
                    objectName: "redundancyListenPortSpin"
                    Layout.preferredWidth: 68
                    Layout.minimumWidth: 52
                    font.pixelSize: 10
                    from: 1
                    to: 65535
                    editable: true
                    implicitHeight: 18
                    textFromValue: function(value, locale) { return String(value) }
                    onValueModified: {
                        root.listenPortValue = value
                        root.apply()
                    }
                }
            }

            // ---- 第三组：对端 ----
            Rectangle {
                Layout.preferredWidth: 1
                Layout.minimumWidth: 1
                Layout.preferredHeight: 14
                Layout.alignment: Qt.AlignVCenter
                color: "#D5D5D5"
            }

            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("对端 IP")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                TextField {
                    id: peerIpField
                    objectName: "redundancyPeerIpField"
                    Layout.preferredWidth: 84
                    Layout.minimumWidth: 34
                    font.pixelSize: 10
                    implicitHeight: 18
                    padding: 2
                    selectByMouse: true
                    onTextChanged: root.peerIpValue = text
                    onTextEdited: root.apply()
                }
            }

            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("端口")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                SpinBox {
                    id: peerPortSpin
                    objectName: "redundancyPeerPortSpin"
                    Layout.preferredWidth: 68
                    Layout.minimumWidth: 52
                    font.pixelSize: 10
                    from: 1
                    to: 65535
                    editable: true
                    implicitHeight: 18
                    textFromValue: function(value, locale) { return String(value) }
                    onValueModified: {
                        root.peerPortValue = value
                        root.apply()
                    }
                }
            }

            // 失联判定：连续收不到这么多次心跳即判定主机失联（心跳每秒一次）。
            RowLayout {
                spacing: 3
                Layout.alignment: Qt.AlignVCenter
                Text {
                    text: qsTr("失联判定")
                    color: "#8C8C8C"
                    font.pixelSize: 10
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.preferredWidth: 40
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                }
                SpinBox {
                    id: lostThresholdSpin
                    objectName: "redundancyLostThresholdSpin"
                    Layout.preferredWidth: 68
                    Layout.minimumWidth: 52
                    font.pixelSize: 10
                    from: 1
                    to: 600
                    editable: true
                    implicitHeight: 18
                    textFromValue: function(value, locale) { return String(value) }
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("连续收不到这么多次心跳（每秒一次）即判定主机失联")
                    onValueModified: {
                        root.lostThresholdValue = value
                        root.apply()
                    }
                }
            }
        }

        // 配置文件路径：单独一行（路径很长，挤进表单会把字段压扁）。
        Text {
            objectName: "redundancyConfigPathText"
            text: root.controller
                  ? qsTr("配置文件: ") + root.controller.redundancyConfigPath()
                  : ""
            color: "#8C8C8C"
            font.pixelSize: 10
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }
    }
}
