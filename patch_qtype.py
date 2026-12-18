# 1) UiViewModel：新增「可用队列类型」接口
p = 'ui/UiViewModel.h'
s = open(p, encoding='utf-8').read()
old = """    /** 自动保存当前项目：改动后延时自动存，程序关闭时也存一次。 */
    Q_INVOKABLE bool autoSaveProject();"""
new = """    /** 自动保存当前项目：改动后延时自动存，程序关闭时也存一次。 */
    Q_INVOKABLE bool autoSaveProject();
    /** 可用的队列类型：类型注册表里能建队列的类型（事件类型不在其中）。 */
    Q_INVOKABLE QVariantList queueTypeOptions() const;"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)

p = 'ui/UiViewModel.cpp'
s = open(p, encoding='utf-8').read()
old = """QVariantMap UiViewModel::listDirectory(const QString &path) const"""
new = """QVariantList UiViewModel::queueTypeOptions() const
{
    // 只有能建队列的类型才算队列类型：事件类型（插件的音视频卡片等）不在其中。
    QVariantList options;
    const ls::ShowTypeRegistry &registry = ls::ShowTypeRegistry::instance();
    for (const QString &typeId : registry.typeIds()) {
        const ls::ShowTypeDescriptor descriptor = registry.descriptor(typeId);
        if (!descriptor.queueFactory)
            continue;
        options.append(QVariantMap {
            { QStringLiteral("typeId"), typeId },
            { QStringLiteral("name"), descriptor.name.isEmpty() ? typeId : descriptor.name } });
    }
    return options;
}

QVariantMap UiViewModel::listDirectory(const QString &path) const"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('vm ok')

# 2) 队列面板的下拉：用队列类型列表
p = 'ui/qml/QueuePanel.qml'
s = open(p, encoding='utf-8').read()
old = """                    model: root.controller ? queueTypes() : []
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
                    }"""
new = """                    model: root.controller ? root.controller.queueTypeOptions() : []
                    // 下拉框显示中文类型名，内部仍保留 typeId 供新增队列使用。
                    // 数据取「可用的队列类型」，不是事件卡片库（那是事件类型）。"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('panel ok')

# 3) 主菜单的「新增队列」：用队列类型
p = 'ui/qml/main.qml'
s = open(p, encoding='utf-8').read()
old = """                onTriggered: function () {
                    if (!vm || vm.palette.length === 0)
                        return
                    vm.addQueue(vm.palette[0].typeId)
                }"""
new = """                onTriggered: function () {
                    if (!vm)
                        return
                    // 新增的是队列：取可用的队列类型，不是事件类型。
                    const options = vm.queueTypeOptions()
                    if (options.length === 0)
                        return
                    vm.addQueue(options[0].typeId)
                }"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('main ok')
