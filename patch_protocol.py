# ---------- core：统一协议 ----------
p = 'core/include/lightshow/EventMethod.h'
s = open(p, encoding='utf-8').read()

old = """    /** 为某个事件类型注册通用方法（ArtNet 报文 / 通用十六进制报文）。 */
    void registerCommonMethods(const QString &typeId);"""
new = """    /** 为某个事件类型注册通用方法（ArtNet 报文 / 通用十六进制报文）。 */
    void registerCommonMethods(const QString &typeId);

    /**
     * 统一协议：程序配置项决定所有事件用哪种协议（Modbus / ArtNet / 通用），
     * 事件自己不再各选各的。存的是方法名（writeMultipleRegisters / artnetDmx / rawHex）。
     */
    void setEventProtocol(const QString &method) { m_eventProtocol = method; }
    QString eventProtocol() const { return m_eventProtocol; }"""
assert old in s
s = s.replace(old, new, 1)

old = """private:
    QHash<QString, QList<EventMethodSpec>> m_methods;"""
new = """private:
    QHash<QString, QList<EventMethodSpec>> m_methods;
    QString m_eventProtocol = QStringLiteral("writeMultipleRegisters");   // 统一协议（方法名）"""
assert old in s
s = s.replace(old, new, 1)

# 自由函数：协议名 → 方法名
old = """/** 事件方法注册表：方法按事件类型分组，每组固定 200 个槽位。 */"""
new = """/** 协议名 → 方法名：程序配置里的协议（Modbus TCP / ArtNet / 通用）落到具体方法。 */
QString protocolMethodName(const QString &protocol);

/** 事件方法注册表：方法按事件类型分组，每组固定 200 个槽位。 */"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)

p = 'core/src/EventMethod.cpp'
s = open(p, encoding='utf-8').read()
old = """int eventMethodBaseAddress(const QString &typeId, bool *ok)"""
new = """QString protocolMethodName(const QString &protocol)
{
    // 程序配置里写协议名，内部落到方法名。
    if (protocol.compare(QStringLiteral("ArtNet"), Qt::CaseInsensitive) == 0
        || protocol == QStringLiteral("artnetDmx"))
        return QStringLiteral("artnetDmx");
    if (protocol.compare(QStringLiteral("通用"), Qt::CaseInsensitive) == 0
        || protocol.compare(QStringLiteral("通用十六进制"), Qt::CaseInsensitive) == 0
        || protocol == QStringLiteral("rawHex"))
        return QStringLiteral("rawHex");
    return QStringLiteral("writeMultipleRegisters");   // 默认：Modbus（写多个寄存器）
}

int eventMethodBaseAddress(const QString &typeId, bool *ok)"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)

# ---------- core：事件按统一协议创建 ----------
p = 'core/src/Registry.cpp'
s = open(p, encoding='utf-8').read()
old = """    // 事件对象里的默认值：方法、槽位、参数、目标点位都不留空，
    // 属性页打开即可用；插件预置的默认 payload 优先，缺的按方法定义补。
    const ShowTypeDescriptor &descriptor = it.value();
    EventPayload payload = event->payload();
    if (payload.method.isEmpty())
        payload.method = descriptor.defaultPayload.method;"""
new = """    // 事件对象里的默认值：方法、槽位、参数、目标点位都不留空，
    // 属性页打开即可用。
    const ShowTypeDescriptor &descriptor = it.value();
    EventPayload payload = event->payload();
    // 统一协议：程序配置决定所有事件用哪种协议，事件自己不再各选各的。
    const QString protocolMethod = EventMethodRegistry::instance().eventProtocol();
    if (EventMethodRegistry::instance().find(typeId, protocolMethod).isValid())
        payload.method = protocolMethod;
    else if (payload.method.isEmpty())
        payload.method = descriptor.defaultPayload.method;"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('core ok')
