# 1) 从机地址默认 01（一般不会改动）
p = 'plugins/event/av_playback_plugin.cpp'
s = open(p, encoding='utf-8').read()
old = """    def.insert(QStringLiteral("default"), QVariant());   // 留空：按设备填写
    def.insert(QStringLiteral("label"), QStringLiteral("从机地址"));"""
new = """    def.insert(QStringLiteral("default"), 1);   // 默认 01：一般不用改
    def.insert(QStringLiteral("label"), QStringLiteral("从机地址"));"""
assert old in s
s = s.replace(old, new, 1)

old = """        payload.params.insert(QStringLiteral("slave"), QVariant());   // 从机地址留空，按设备填写"""
new = """        payload.params.insert(QStringLiteral("slave"), 1);   // 从机地址默认 01"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('plugin ok')

# 2) core 的 Modbus 方法：从机地址默认 01
p = 'core/src/EventMethod.cpp'
s = open(p, encoding='utf-8').read()
old = """            p.insert(QStringLiteral("slave"), pInt(0, 247, false, QVariant()));"""
new = """            p.insert(QStringLiteral("slave"), pInt(0, 247, false, 1));"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('core ok')

# 3) UiViewModel：日志落盘
p = 'ui/UiViewModel.h'
s = open(p, encoding='utf-8').read()
old = """    /** 读取程序配置里的统一协议。 */"""
new = """    /** 日志文件路径：程序目录下 logs/lightshow-YYYYMMDD.log。 */
    QString logFilePath() const;
    /** 把一条日志追加写入日志文件。 */
    void writeLogToFile(const QString &line);
    /** 读取程序配置里的统一协议。 */"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)

p = 'ui/UiViewModel.cpp'
s = open(p, encoding='utf-8').read()
old = """void UiViewModel::onCoreLog(int level, const QString &message)"""
new = """QString UiViewModel::logFilePath() const
{
    // 日志按天分文件，放在程序目录的 logs 下。
    const QString dir = QDir(QCoreApplication::applicationDirPath())
                            .absoluteFilePath(QStringLiteral("logs"));
    QDir().mkpath(dir);
    return QDir(dir).absoluteFilePath(QStringLiteral("lightshow-%1.log")
                                          .arg(QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))));
}

void UiViewModel::writeLogToFile(const QString &line)
{
    // 日志必须落盘：出问题后现场能翻到记录。
    QFile file(logFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    QTextStream out(&file);
    out << line << "\\n";
    out.flush();
    file.close();
}

void UiViewModel::onCoreLog(int level, const QString &message)"""
assert old in s
s = s.replace(old, new, 1)

old = """    m_logLines.append(QStringLiteral("%1  %2  %3").arg(stamp, name, message));"""
new = """    const QString line = QStringLiteral("%1  %2  %3").arg(stamp, name, message);
    m_logLines.append(line);
    writeLogToFile(line);"""
assert old in s
s = s.replace(old, new, 1)

if '#include <QDate>' not in s:
    s = s.replace('#include <QDateTime>', '#include <QDate>\n#include <QDateTime>', 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('vm ok')
