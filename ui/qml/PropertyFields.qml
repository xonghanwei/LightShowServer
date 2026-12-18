import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 属性字段：按属性 schema 渲染字段与取值。
 * 项目属性页与事件属性页共用这一份渲染，字段增减时两处一起变。
 * repeaterName / fieldPrefix / choicePrefix 让不同窗口使用各自的 objectName，
 * 避免同一界面里出现重名对象。
 */
Item {
    id: root
    property var controller: null
    property var fields: []
    property var values: ({})
    /** 字段版本号：装载字段时自增，用来强制 Repeater 重建委托。 */
    property int revision: 0
    property string repeaterName: "projectFieldsRepeater"
    property string fieldPrefix: "projectField-"
    property string choicePrefix: "projectFieldChoice-"
    /** 只读字段（创建时间、更新时间）用单独的 objectName 前缀，与可编辑字段区分。 */
    property string readonlyPrefix: "projectFieldReadonly-"
    /** 勾选字段（布尔属性）用单独的 objectName 前缀。 */
    property string checkPrefix: "propertyFieldCheck-"
    /** 标签列宽：不同窗口可以按最长标签调整。 */
    property int labelWidth: 84
    /** 是否允许编辑：演出运行中项目属性页只读。 */
    property bool editable: true

    /**
     * 装载字段清单：每个字段带上版本号。
     * Repeater 在 model 内容相同时不会重建委托，而输入框按约定只在创建时取一次初值，
     * 不重建就不会显示新的属性值（例如启动时没有项目、之后才打开项目的情况）。
     */
    function setFields(list) {
        root.revision += 1
        const source = list || []
        const marked = []
        for (let i = 0; i < source.length; ++i) {
            const field = Object.assign({}, source[i])
            field.__rev = root.revision
            marked.push(field)
        }
        root.fields = marked
    }

    function setValues(map) {
        root.values = map || ({})
    }

    /** 字段被编辑：通知上层（协议/方法变了要重画输入项）。 */
    signal fieldEdited(string key, var value)

    function setValue(key, value) {
        const next = Object.assign({}, root.values)
        next[key] = value
        root.values = next
        root.fieldEdited(key, value)
    }

    // 字段的初始取值：用户在输入框里改动后不再回写，避免文本与取值互相触发。
    function valueText(key) {
        const value = root.values[key]
        return value === undefined || value === null ? "" : String(value)
    }

    function optionLabels(field) {
        const options = field.options || []
        const labels = []
        for (let i = 0; i < options.length; ++i)
            labels.push(options[i].label)
        return labels
    }

    function optionValue(field, index) {
        const options = field.options || []
        return index >= 0 && index < options.length ? options[index].value : ""
    }

    function optionIndex(field, value) {
        const options = field.options || []
        for (let i = 0; i < options.length; ++i) {
            // 取值可能是数字或字符串（协议参数的值都是数字），按文本比较。
            if (String(options[i].value) === String(value))
                return i
        }
        return 0
    }

    // 只读字段的显示文本：有值就显示值，没有值说明保存后才会生成。
    function readonlyText(key) {
        const text = root.valueText(key)
        return text === "" ? qsTr("保存后生成") : text
    }

    implicitHeight: fieldColumn.implicitHeight

    ColumnLayout {
        id: fieldColumn
        anchors.fill: parent
        spacing: 4

        Repeater {
            objectName: root.repeaterName
            model: root.fields
            delegate: RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: modelData.label
                    Layout.preferredWidth: root.labelWidth
                    Layout.minimumWidth: root.labelWidth
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    color: "#555555"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                TextField {
                    id: fieldInput
                    objectName: root.fieldPrefix + modelData.key
                    // 勾选型字段不画输入框：只有复选框。
                    visible: modelData.type !== "choice" && modelData.type !== "readonly"
                             && modelData.type !== "check"
                    Layout.fillWidth: true
                    enabled: root.editable
                    // 文本只做一次性初始赋值：之后由用户输入单向写回取值。
                    text: ""
                    placeholderText: modelData.type === "time" ? "HH:mm:ss"
                                  : (modelData.placeholder || "")
                    Component.onCompleted: fieldInput.text = root.valueText(modelData.key)
                    onTextChanged: function () {
                        root.setValue(modelData.key, text)
                    }
                }
                ComboBox {
                    id: fieldChoice
                    objectName: root.choicePrefix + modelData.key
                    visible: modelData.type === "choice"
                    Layout.fillWidth: true
                    enabled: root.editable
                    model: root.optionLabels(modelData)
                    Component.onCompleted: fieldChoice.currentIndex = root.optionIndex(
                        modelData, root.valueText(modelData.key))
                    onActivated: function (index) {
                        root.setValue(modelData.key, root.optionValue(modelData, index))
                    }
                }
                // 勾选字段（布尔属性）：复选框，取值为 "true" / "false"。
                CheckBox {
                    id: fieldCheck
                    objectName: root.checkPrefix + modelData.key
                    visible: modelData.type === "check"
                    Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                    enabled: root.editable
                    checked: root.valueText(modelData.key) === "true"
                    Component.onCompleted: fieldCheck.checked = root.valueText(modelData.key) === "true"
                    onToggled: root.setValue(modelData.key, checked ? "true" : "false")
                }
                // 只读字段（创建时间、更新时间）：显示文本，不能编辑也不回写。
                Text {
                    id: fieldReadonly
                    objectName: root.readonlyPrefix + modelData.key
                    visible: modelData.type === "readonly"
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    color: "#8C8C8C"
                    font.pixelSize: 12
                    text: root.readonlyText(modelData.key)
                    elide: Text.ElideRight
                }
            }
        }
    }
}
