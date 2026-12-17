import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window
    objectName: "mainWindow"
    visible: true
    width: 1400
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    color: "#FFFFFF"
    title: qsTr("LightShow 演出编辑器") + (vm ? " - " + vm.projectName : "")

    // 状态栏时钟：系统当前时刻，由内置定时器每秒刷新。
    property string wallClockText: ""
    // 文件对话框引用（供测试与调试访问）。
    property alias openProjectFileDialog: openFileDialog
    property alias saveProjectFileDialog: saveFileDialog
    property alias newProjectFolderFileDialog: newProjectFolderDialog
    property alias defaultDirectoryDialog: defaultFolderDialog

    Timer {
        id: wallClockTimer
        interval: 1000
        repeat: true
        running: true
        onTriggered: {
            if (vm)
                window.wallClockText = vm.formatWallClock()
        }
    }

    function addFirstEvent() {
        if (!vm || vm.queues.length === 0)
            return
        const queueId = vm.queues[0].id
        for (let i = 0; i < vm.palette.length; ++i) {
            const typeId = vm.palette[i].typeId
            if (vm.canAddEvent(queueId, typeId)) {
                vm.addEvent(queueId, typeId, vm.timeline.currentMs)
                return
            }
        }
    }

    // 保存项目：存回当前项目所在目录（覆盖当前文件）；
    // 项目还没落盘时改为另存，由文件对话框指定位置。
    function saveCurrentProject() {
        if (!vm)
            return
        const path = vm.currentProjectPath()
        if (path !== "") {
            vm.saveProject(path)
            return
        }
        window.saveProjectAsDialog()
    }

    // 打开项目：标准文件选择对话框（独立窗口），只列项目文件。
    function openProjectDialog() {
        if (!vm)
            return
        openFileDialog.currentFolder = vm.defaultProjectDirectoryUrl()
        openFileDialog.open()
    }

    // 另存为：另存到别的目录，文件名默认取当前项目名。
    function saveProjectAsDialog() {
        if (!vm)
            return
        saveFileDialog.currentFolder = vm.defaultProjectDirectoryUrl()
        saveFileDialog.selectedFile = vm.defaultSaveFileUrl()
        saveFileDialog.open()
    }

    // 设置程序配置里的默认项目保存目录。
    function pickDefaultDirectory() {
        if (!vm)
            return
        defaultFolderDialog.currentFolder = vm.defaultProjectDirectoryUrl()
        defaultFolderDialog.open()
    }

    // 目录对话框的结果：优先取用户实际选中的目录，没有则取当前目录。
    function folderResult(dialog) {
        const selected = dialog.selectedFolder
        return selected !== undefined && selected.toString() !== "" ? selected : dialog.currentFolder
    }

    // 打开项目：把对话框选中的路径交给后端处理（对话框 onAccepted 的处理逻辑）。
    function applyOpenProject(fileUrl) {
        if (vm)
            vm.openProjectUrl(fileUrl)
    }

    // 另存为：把对话框选中的路径交给后端写盘（对话框 onAccepted 的处理逻辑）。
    function applySaveProject(fileUrl) {
        if (vm)
            vm.saveProjectUrl(fileUrl)
    }

    // 新建项目：应用所选的保存目录（对话框 onAccepted 的处理逻辑）。
    function applyProjectFolder(folderUrl) {
        if (!vm)
            return
        newProjectWindow.directory = vm.localFilePath(folderUrl)
    }

    // 设置默认保存目录：把目录交给后端写进程序配置文件（对话框 onAccepted 的处理逻辑）。
    function applyDefaultDirectory(folderUrl) {
        if (vm)
            vm.setDefaultProjectDirectoryUrl(folderUrl)
    }

    // 保存项目的快捷键：Ctrl+S 存回当前项目所在目录。
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: function () { window.saveCurrentProject() }
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("文件")
            MenuItem { text: qsTr("新建项目"); onTriggered: function () { newProjectWindow.openForNew() } }
            MenuItem { text: qsTr("打开项目"); onTriggered: function () { window.openProjectDialog() } }
            MenuItem {
                text: qsTr("保存项目") + "  (Ctrl+S)"
                onTriggered: function () { window.saveCurrentProject() }
            }
            MenuItem { text: qsTr("另存为"); onTriggered: function () { window.saveProjectAsDialog() } }
            MenuItem {
                objectName: "closeProjectMenuItem"
                text: qsTr("关闭项目")
                // 没有项目时无可关闭。
                enabled: vm && vm.hasProject
                onTriggered: function () { vm.closeProject() }
            }
            MenuItem {
                text: qsTr("设置默认保存目录…")
                onTriggered: function () { window.pickDefaultDirectory() }
            }
            MenuSeparator {}
            MenuItem { text: qsTr("退出"); onTriggered: function () { window.close() } }
        }
        Menu {
            title: qsTr("队列")
            MenuItem {
                text: qsTr("新增队列")
                enabled: vm && !vm.running
                onTriggered: function () {
                    if (!vm || vm.palette.length === 0)
                        return
                    vm.addQueue(vm.palette[0].typeId)
                }
            }
        }
        Menu {
            title: qsTr("事件")
            MenuItem {
                text: qsTr("新增事件到首个队列")
                enabled: vm && !vm.running
                onTriggered: function () { window.addFirstEvent() }
            }
            MenuItem {
                text: qsTr("事件卡片库")
                onTriggered: function () { paletteWindow.toggleVisible() }
            }
        }
        Menu {
            title: qsTr("日志")
            MenuItem { text: qsTr("运行日志"); onTriggered: function () { logWindow.show() } }
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.margins: 4
            Button {
                objectName: "addEventButton"
                text: qsTr("新增事件")
                enabled: vm && !vm.running
                onClicked: function () { window.addFirstEvent() }
            }
            Button {
                objectName: "eventPaletteButton"
                text: qsTr("事件卡片")
                onClicked: function () { paletteWindow.toggleVisible() }
            }
            Button {
                objectName: "logButton"
                text: qsTr("日志")
                onClicked: function () { logWindow.show() }
            }
            Item { Layout.fillWidth: true }
            Text {
                text: vm ? vm.status : ""
                color: "#1565C0"
                font.bold: true
            }
        }
    }

    // 中间内容大卡片容器：把项目卡片、时间轴卡片、队列与事件卡片都装进去。
    // 底部状态栏（footer）与菜单栏（menuBar）仍保持在容器之外。
    Rectangle {
        id: contentCard
        objectName: "contentCard"
        anchors.fill: parent
        anchors.margins: 8
        color: "#FAFAFA"
        border.color: "#E0E0E0"
        radius: 6

        ColumnLayout {
            id: contentLayout
            objectName: "contentLayout"
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            ProjectCard {
                Layout.fillWidth: true
                controller: vm
                gatewayConfigDialog: gatewayDialog
                propertiesWindow: projectProps
                hostGeometry: Qt.rect(window.x, window.y, window.width, window.height)
            }

            TimelineCard {
                id: timelineCard
                Layout.fillWidth: true
                controller: vm
            }

            // 演出时刻喂给时间轴卡片：卡片只预留时间输入接口，自己不计时。
            // 演出没运行时时间不动，标签与红色箭头也就停在原地。
            Connections {
                target: vm
                function onTimelineChanged() {
                    if (vm && vm.timeline)
                        timelineCard.setCurrentTime(vm.timeline.currentMs)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                QueuePanel {
                    id: queuePanel
                    objectName: "queuePanel"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    controller: vm
                    // 事件轨道与时间轴卡片共享视口比例，位置滑块需双向联动。
                    timelineCard: timelineCard
                    propertiesDialog: propsDialog
                    queuePropertiesDialog: queuePropsWindow
                }
            }
        }
    }

    footer: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.margins: 4
            Text { text: vm ? vm.projectName : "" }
            Item { Layout.fillWidth: true }
            Text { text: vm && vm.lastError ? qsTr("错误: ") + vm.lastError : ""; color: "#C62828" }
            Text { text: window.wallClockText }
        }
    }

    EventProperties { id: propsDialog; objectName: "propertiesDialog"; controller: vm }
    ProjectProperties {
        id: projectProps
        objectName: "projectPropertiesWindow"
        controller: vm
        hostGeometry: Qt.rect(window.x, window.y, window.width, window.height)
    }
    NewProjectWindow {
        id: newProjectWindow
        objectName: "newProjectWindow"
        controller: vm
        folderDialog: newProjectFolderDialog
        hostGeometry: Qt.rect(window.x, window.y, window.width, window.height)
    }
    QueuePropertiesDialog {
        id: queuePropsWindow
        controller: vm
        eventPropertiesDialog: propsDialog
    }
    LogWindow { id: logWindow; objectName: "logWindow" }
    GatewayConfigDialog {
        id: gatewayDialog
        controller: vm
        hostGeometry: Qt.rect(window.x, window.y, window.width, window.height)
    }
    EventPalette { id: paletteWindow; controller: vm }

    // 打开项目：只列项目文件（json），路径栏可直接输入别的盘符。
    FileDialog {
        id: openFileDialog
        objectName: "openProjectDialog"
        title: qsTr("打开项目")
        nameFilters: [qsTr("项目文件 (*.json)"), qsTr("所有文件 (*)")]
        fileMode: FileDialog.OpenFile
        onAccepted: window.applyOpenProject(openFileDialog.selectedFile)
    }

    // 另存为：文件名默认取当前项目名。
    FileDialog {
        id: saveFileDialog
        objectName: "saveProjectDialog"
        title: qsTr("另存为")
        nameFilters: [qsTr("项目文件 (*.json)"), qsTr("所有文件 (*)")]
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        onAccepted: window.applySaveProject(saveFileDialog.selectedFile)
    }

    // 新建项目：挑保存目录。
    FolderDialog {
        id: newProjectFolderDialog
        objectName: "newProjectFolderDialog"
        title: qsTr("选择保存目录")
        onAccepted: window.applyProjectFolder(window.folderResult(newProjectFolderDialog))
    }

    // 设置程序配置里的默认项目保存目录。
    FolderDialog {
        id: defaultFolderDialog
        objectName: "defaultFolderDialog"
        title: qsTr("设置默认保存目录")
        onAccepted: window.applyDefaultDirectory(window.folderResult(defaultFolderDialog))
    }

    // 事件卡片库默认停靠在主窗口右侧（启动时不显示，需要时再打开）。
    Component.onCompleted: {
        if (vm) {
            window.wallClockText = vm.formatWallClock()
            if (vm.timeline)
                timelineCard.setCurrentTime(vm.timeline.currentMs)
        }
        const screen = Screen.primaryScreen
        if (!screen)
            return
        const area = screen.availableGeometry
        const targetX = window.x + window.width + 8
        paletteWindow.x = Math.max(area.x, Math.min(targetX,
                                                    area.x + area.width - paletteWindow.width))
        paletteWindow.y = Math.max(area.y, Math.min(window.y,
                                                    area.y + area.height - paletteWindow.height))
    }
}
