import re

# 1) 后缀统一为 .lsproj（自定义加密格式后缀）
p = 'ui/UiViewModel.cpp'
s = open(p, encoding='utf-8').read()
old = """    if (!name.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
        name += QStringLiteral(".json");"""
new = """    // 项目文件是自定义加密格式：后缀 .lsproj。
    if (!name.endsWith(QStringLiteral(".lsproj"), Qt::CaseInsensitive))
        name += QStringLiteral(".lsproj");"""
assert old in s
s = s.replace(old, new, 1)

old = """    QString path = QDir(dir).absoluteFilePath(base + QStringLiteral(".json"));
    int index = 1;
    while (QFile::exists(path)) {
        path = QDir(dir).absoluteFilePath(QStringLiteral("%1-%2.json").arg(base).arg(index));"""
new = """    QString path = QDir(dir).absoluteFilePath(base + QStringLiteral(".lsproj"));
    int index = 1;
    while (QFile::exists(path)) {
        path = QDir(dir).absoluteFilePath(QStringLiteral("%1-%2.lsproj").arg(base).arg(index));"""
assert old in s
s = s.replace(old, new, 1)

old = """        QDir(defaultProjectDirectory()).absoluteFilePath(name + QStringLiteral(".json"));"""
new = """        QDir(defaultProjectDirectory()).absoluteFilePath(name + QStringLiteral(".lsproj"));"""
assert old in s
s = s.replace(old, new, 1)

# 目录列举：项目文件后缀
old = """        dir.entryList(QStringList{QStringLiteral("*.json")},"""
new = """        dir.entryList(QStringList{QStringLiteral("*.lsproj"), QStringLiteral("*.json")},"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('vm ok')

# 2) 文件对话框过滤器
p = 'ui/qml/main.qml'
s = open(p, encoding='utf-8').read()
old = """        nameFilters: [qsTr("项目文件 (*.json)"), qsTr("所有文件 (*)")]"""
new = """        nameFilters: [qsTr("项目文件 (*.lsproj)"), qsTr("所有文件 (*)")]"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('main ok')

# 3) 新建项目窗口的默认文件名
p = 'ui/qml/NewProjectWindow.qml'
s = open(p, encoding='utf-8').read()
old = """        root.fileName = "project.json\""""
new = """        root.fileName = "project.lsproj\""""
assert old in s
s = s.replace(old, new, 1)
old = """                placeholderText: qsTr("project.json")"""
new = """                placeholderText: qsTr("project.lsproj")"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('newproj ok')
