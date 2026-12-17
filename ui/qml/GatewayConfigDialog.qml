import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 网关配置子窗口：默认只显示网关列表概要，
 * 需要时点「编辑」展开连接参数（Modbus TCP / UDP 需服务器 IP 与端口，MQTT 另需账号、密码与主题）。
 * 确定后整体提交到项目（新增/修改/删除一次生效）。
 */
Window {
    id: root
    objectName: "gatewayConfigWindow"
    property var controller: null
    /** 主窗口所在位置：子窗口按它居中，多显示器下不会跑到别的屏。 */
    property rect hostGeometry: Qt.rect(0, 0, 0, 0)

    title: qsTr("网关配置")
    width: root.editing ? 760 : 560
    height: root.editing ? 460 : 380
    minimumWidth: 520
    minimumHeight: 320

    // 编辑中的网关列表（确定后一次性提交）
    property var gateways: []
    property int currentIndex: -1
    // 连接参数默认不显示，点「编辑」才展开。
    property bool editing: false
    // 演出运行中禁止修改网关配置：只读查看。
    readonly property bool editable: root.controller && !root.controller.running

    readonly property var protocolOptions: [
        qsTr("Modbus TCP"),
        qsTr("Modbus UDP"),
        qsTr("MQTT")
    ]

    function isMqtt(protocol) {
        return protocol === qsTr("MQTT")
    }

    function loadFromProject() {
        const source = root.controller ? root.controller.gatewayConfigs() : []
        const list = []
        for (let i = 0; i < source.length; ++i)
            list.push(source[i])
        root.gateways = list
        root.currentIndex = list.length > 0 ? 0 : -1
        // 每次打开都是概要视图：详情按需展开。
        root.editing = false
    }

    function currentGateway() {
        if (root.currentIndex < 0 || root.currentIndex >= root.gateways.length)
            return ({})
        return root.gateways[root.currentIndex]
    }

    // 注意：数组改动后必须整体重新赋值，QML 才能发出属性变更通知。
    function updateCurrent(field, value) {
        if (!root.editable)
            return
        if (root.currentIndex < 0 || root.currentIndex >= root.gateways.length)
            return
        const list = root.gateways.slice()
        const item = Object.assign({}, list[root.currentIndex])
        item[field] = value
        list[root.currentIndex] = item
        root.gateways = list
    }

    function addGateway() {
        if (!root.editable)
            return
        const list = root.gateways.slice()
        list.push({
            "id": "",
            "name": qsTr("新网关"),
            "number": list.length + 1,
            "enabled": true,
            "protocol": qsTr("Modbus TCP"),
            "uplinkType": qsTr("Modbus TCP"),
            "host": "127.0.0.1",
            "port": 502,
            "username": "",
            "password": "",
            "topic": "lightshow"
        })
        root.gateways = list
        root.currentIndex = list.length - 1
        // 新增后展开参数，直接填写连接信息。
        root.editing = true
    }

    function removeCurrent() {
        if (!root.editable)
            return
        if (root.currentIndex < 0 || root.currentIndex >= root.gateways.length)
            return
        const list = root.gateways.slice()
        list.splice(root.currentIndex, 1)
        root.gateways = list
        root.currentIndex = list.length > 0 ? Math.min(root.currentIndex, list.length - 1) : -1
        if (root.gateways.length === 0)
            root.editing = false
    }

    function submit() {
        if (!root.controller || !root.editable)
            return
        if (root.controller.applyGatewayConfigs(root.gateways))
            root.close()
    }

    /** 居中显示：按窗口实际所在屏幕定位（多显示器环境下不会跑到副屏）。 */
    function centerOnScreen() {
        // 主窗口几何优先：多显示器下按主窗口位置居中最贴近用户视线。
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

    /** 供项目卡片的齿轮按钮调用。 */
    function openDialog() {
        root.loadFromProject()
        root.show()
        root.centerOnScreen()
        root.raise()
        root.requestActivate()
    }

    Component.onCompleted: {
        // 打开时居中显示。
        const screen = Screen.primaryScreen
        if (screen) {
            const area = screen.availableGeometry
            root.x = area.x + Math.max(0, (area.width - root.width) / 2)
            root.y = area.y + Math.max(0, (area.height - root.height) / 2)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("网关配置"); font.bold: true; color: "#222222" }
            Item { Layout.fillWidth: true }
            Text {
                text: root.editing ? qsTr("编辑连接参数后确定生效")
                                  : qsTr("列表只显示概要，点「编辑」查看连接参数")
                color: "#8C8C8C"
                font.pixelSize: 11
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // 左侧：网关列表
            ColumnLayout {
                Layout.preferredWidth: 200
                Layout.fillHeight: true
                spacing: 6

                Text { text: qsTr("网关列表"); font.bold: true; color: "#222222" }
                ListView {
                    id: gatewayList
                    objectName: "gatewayListView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.gateways
                    currentIndex: root.currentIndex
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        id: gatewayRow
                        width: ListView.view.width
                        height: 28
                        radius: 3
                        color: index === root.currentIndex ? "#DCEBFB" : "transparent"
                        border.color: index === root.currentIndex ? "#1565C0" : "transparent"

                        Text {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            color: modelData.enabled ? "#222222" : "#9E9E9E"
                            // 概要：名称、协议与启用状态，连接参数不在列表里铺开。
                            text: (modelData.name !== undefined ? modelData.name : qsTr("未命名"))
                                  + " · " + modelData.protocol
                                  + (modelData.enabled ? "" : " · " + qsTr("已禁用"))
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.currentIndex = index
                        }
                    }
                }
                Text {
                    text: qsTr("暂无网关")
                    visible: root.gateways.length === 0
                    color: "#8C8C8C"
                    font.pixelSize: 11
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Button {
                        objectName: "gatewayAddButton"
                        text: qsTr("新增")
                        font.pixelSize: 11
                        implicitHeight: 24
                        enabled: root.editable
                        onClicked: root.addGateway()
                    }
                    Button {
                        objectName: "gatewayEditButton"
                        text: qsTr("编辑")
                        font.pixelSize: 11
                        implicitHeight: 24
                        enabled: root.editable && root.currentIndex >= 0
                        onClicked: root.editing = true
                    }
                    Button {
                        objectName: "gatewayDeleteButton"
                        text: qsTr("删除")
                        font.pixelSize: 11
                        implicitHeight: 24
                        enabled: root.editable && root.currentIndex >= 0
                        onClicked: root.removeCurrent()
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: "#E0E0E0"
                visible: root.editing
            }

            // 连接参数：默认不显示，点「编辑」才展开。
            ScrollView {
                objectName: "gatewayParamsArea"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                visible: root.editing

                ColumnLayout {
                    id: paramColumn
                    width: parent.width
                    spacing: 6

                    Text {
                        text: root.currentIndex >= 0 ? qsTr("连接参数") : qsTr("请选择或新增网关")
                        font.bold: true
                        color: "#222222"
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 6

                        Text { text: qsTr("名称"); color: "#8C8C8C"; font.pixelSize: 11 }
                        TextField {
                            objectName: "gatewayNameField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            text: root.currentGateway().name !== undefined ? root.currentGateway().name : ""
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("name", text)
                        }

                        Text { text: qsTr("协议"); color: "#8C8C8C"; font.pixelSize: 11 }
                        ComboBox {
                            id: protocolCombo
                            objectName: "gatewayProtocolCombo"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            model: root.protocolOptions
                            enabled: root.editable && root.currentIndex >= 0
                            currentIndex: {
                                const proto = root.currentGateway().protocol
                                for (let i = 0; i < root.protocolOptions.length; ++i) {
                                    if (root.protocolOptions[i] === proto)
                                        return i
                                }
                                return 0
                            }
                            onActivated: function (index) {
                                root.updateCurrent("protocol", root.protocolOptions[index])
                                root.updateCurrent("uplinkType", root.protocolOptions[index])
                            }
                        }

                        Text { text: qsTr("服务器 IP"); color: "#8C8C8C"; font.pixelSize: 11 }
                        TextField {
                            objectName: "gatewayHostField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            placeholderText: qsTr("如 127.0.0.1")
                            text: root.currentGateway().host !== undefined ? root.currentGateway().host : ""
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("host", text)
                        }

                        Text { text: qsTr("端口"); color: "#8C8C8C"; font.pixelSize: 11 }
                        TextField {
                            objectName: "gatewayPortField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            placeholderText: qsTr("如 502")
                            text: root.currentGateway().port !== undefined
                                  ? String(root.currentGateway().port) : ""
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("port", parseInt(text))
                        }

                        Text {
                            text: qsTr("账号")
                            color: "#8C8C8C"
                            font.pixelSize: 11
                            visible: root.isMqtt(root.currentGateway().protocol)
                        }
                        TextField {
                            objectName: "gatewayUserField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            placeholderText: qsTr("MQTT 用户名")
                            text: root.currentGateway().username !== undefined
                                  ? root.currentGateway().username : ""
                            visible: root.isMqtt(root.currentGateway().protocol)
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("username", text)
                        }

                        Text {
                            text: qsTr("密码")
                            color: "#8C8C8C"
                            font.pixelSize: 11
                            visible: root.isMqtt(root.currentGateway().protocol)
                        }
                        TextField {
                            objectName: "gatewayPasswordField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            echoMode: TextInput.Password
                            placeholderText: qsTr("MQTT 密码")
                            text: root.currentGateway().password !== undefined
                                  ? root.currentGateway().password : ""
                            visible: root.isMqtt(root.currentGateway().protocol)
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("password", text)
                        }

                        Text {
                            text: qsTr("主题")
                            color: "#8C8C8C"
                            font.pixelSize: 11
                            visible: root.isMqtt(root.currentGateway().protocol)
                        }
                        TextField {
                            objectName: "gatewayTopicField"
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            placeholderText: qsTr("如 lightshow/venue1")
                            text: root.currentGateway().topic !== undefined
                                  ? root.currentGateway().topic : ""
                            visible: root.isMqtt(root.currentGateway().protocol)
                            enabled: root.editable && root.currentIndex >= 0
                            onEditingFinished: root.updateCurrent("topic", text)
                        }

                        Text { text: qsTr("启用"); color: "#8C8C8C"; font.pixelSize: 11 }
                        CheckBox {
                            objectName: "gatewayEnabledCheck"
                            text: qsTr("启用该网关")
                            font.pixelSize: 11
                            checked: root.currentGateway().enabled !== undefined
                                     ? root.currentGateway().enabled : true
                            enabled: root.editable && root.currentIndex >= 0
                            onToggled: root.updateCurrent("enabled", checked)
                        }
                    }
                }
            }
        }

        // 底部：取消与确定
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Item { Layout.fillWidth: true }
            Button {
                objectName: "gatewayCancelButton"
                text: qsTr("取消")
                font.pixelSize: 11
                implicitHeight: 26
                onClicked: root.close()
            }
            Button {
                objectName: "gatewaySaveButton"
                text: qsTr("确定")
                font.pixelSize: 11
                implicitHeight: 26
                enabled: root.editable
                onClicked: root.submit()
            }
        }
    }
}
