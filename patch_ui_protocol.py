p = 'core/src/EventMethod.cpp'
s = open(p, encoding='utf-8').read()

old = """    {
        QVariantMap p;
        // 数据数量与数据内容都留空：由事件卡片（属性页）填写。
        p.insert(QStringLiteral("byteCount"), pInt(0, 1500, false, QVariant()));
        p.insert(QStringLiteral("payload"), pString(false));"""
new = """    {
        // Modbus「写多个寄存器」(FC16)：所有类型都要能用 Modbus 协议。
        // 插件类型自带同名方法（字段与取值约束更全），不覆盖。
        if (!registry.contains(typeId, QStringLiteral("writeMultipleRegisters"))) {
            QVariantMap p;
            p.insert(QStringLiteral("slave"), pIntNamed(0, 247, QStringLiteral("从机地址"), false, QVariant()));
            p.insert(QStringLiteral("function"), pIntNamed(0, 255, QStringLiteral("功能码"), false, 16));
            p.insert(QStringLiteral("address"), pIntNamed(0, 65535, QStringLiteral("起始地址"), false, 1));
            p.insert(QStringLiteral("value"), pIntNamed(0, 65535, QStringLiteral("寄存器数据"), false, 0));
            EventMethodSpec spec;
            spec.typeId = typeId;
            spec.method = QStringLiteral("writeMultipleRegisters");
            spec.displayName = QStringLiteral("写多个寄存器");
            spec.withoutTriggerPoint = true;
            spec.params = p;
            PointBinding binding;
            binding.pointName = QStringLiteral("av.cmd.a01");
            binding.action = PointAction::Write;
            binding.valueExpr = QStringLiteral("params.value");
            binding.addressExpr = QStringLiteral("params.address");
            binding.slaveExpr = QStringLiteral("params.slave");
            binding.functionCodeExpr = QStringLiteral("params.function");
            binding.blockWrite = true;
            spec.bindings.append(binding);
            registry.registerMethod(typeId, spec);
        }
    }
    {
        QVariantMap p;
        // 数据数量与数据内容都留空：由事件卡片（属性页）填写。
        p.insert(QStringLiteral("byteCount"), pInt(0, 1500, false, QVariant()));
        p.insert(QStringLiteral("payload"), pString(false));"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('core ok')

# UI：属性页改成「协议」下拉，隐藏「方法槽」
p = 'ui/UiViewModel.cpp'
s = open(p, encoding='utf-8').read()

old = """        if (!payload.method.isEmpty()) {
            keys.append(QStringLiteral("method"));
            // 方法参数（协议级配置，如 Modbus 起始地址、寄存器数据）：
            // 按方法表里的参数 schema 列出，值取自事件 payload 的参数。
            const ls::EventMethodSpec spec =
                ls::EventMethodRegistry::instance().find(typeId, payload.method);
            for (auto it = spec.params.cbegin(); it != spec.params.cend(); ++it)
                keys.append(QStringLiteral("params.%1").arg(it.key()));
        }
        if (payload.methodSlot != 0)
            keys.append(QStringLiteral("methodSlot"));"""
new = """        if (!payload.method.isEmpty()) {
            // 使用者只关心用哪种协议（Modbus / ArtNet / 通用），不关心内部方法名。
            keys.append(QStringLiteral("protocol"));
            // 方法参数（协议级配置，如 Modbus 起始地址、寄存器数据）：
            // 按方法表里的参数 schema 列出，值取自事件 payload 的参数。
            const ls::EventMethodSpec spec =
                ls::EventMethodRegistry::instance().find(typeId, payload.method);
            for (auto it = spec.params.cbegin(); it != spec.params.cend(); ++it)
                keys.append(QStringLiteral("params.%1").arg(it.key()));
        }"""
assert old in s
s = s.replace(old, new, 1)

# 协议字段的选项与类型
old = """        if (key == QStringLiteral("method")) {
            // 方法（协议）用下拉选：列出该事件类型实际可用的方法（不含预留槽）。
            fieldType = QStringLiteral("choice");
            const ls::EventMethodRegistry &registry = ls::EventMethodRegistry::instance();
            for (const QString &method : registry.methods(typeId)) {
                const int slot = registry.slotOf(typeId, method);
                if (registry.isReservedSlot(typeId, slot))
                    continue;
                const ls::EventMethodSpec spec = registry.find(typeId, method);
                options.append(QVariantMap {
                    { QStringLiteral("value"), method },
                    { QStringLiteral("label"), spec.displayName.isEmpty() ? method : spec.displayName } });
            }
        }"""
new = """        if (key == QStringLiteral("protocol")) {
            // 协议用下拉选：使用者选协议，不选内部方法名。
            fieldType = QStringLiteral("choice");
            options.append(QVariantMap { { QStringLiteral("value"), QStringLiteral("writeMultipleRegisters") },
                                         { QStringLiteral("label"), QStringLiteral("Modbus（写多个寄存器）") } });
            options.append(QVariantMap { { QStringLiteral("value"), QStringLiteral("artnetDmx") },
                                         { QStringLiteral("label"), QStringLiteral("ArtNet DMX") } });
            options.append(QVariantMap { { QStringLiteral("value"), QStringLiteral("rawHex") },
                                         { QStringLiteral("label"), QStringLiteral("通用十六进制") } });
        }"""
assert old in s
s = s.replace(old, new, 1)

# 读写 protocol
old = """    // 方法参数（协议级配置）：从 payload.params 里取。"""
new = """    if (field == QStringLiteral("protocol"))
        return protocolOfMethod(event->payload().method);

    // 方法参数（协议级配置）：从 payload.params 里取。"""
assert old in s
s = s.replace(old, new, 1)

old = """        } else if (key == QStringLiteral("method")) {
            payload.method = value.toString();
            // 方法槽跟着方法走：执行时按槽位找方法，槽位不改会跑成旧方法。
            payload.methodSlot = ls::EventMethodRegistry::instance()
                                     .slotOf(event->typeId(), payload.method);
            payloadChanged = true;
        }"""
new = """        } else if (key == QStringLiteral("protocol")) {
            // 协议 → 方法：使用者选协议，内部按协议定位方法与槽位。
            payload.method = value.toString();
            payload.methodSlot = ls::EventMethodRegistry::instance()
                                     .slotOf(event->typeId(), payload.method);
            payloadChanged = true;
        }"""
assert old in s
s = s.replace(old, new, 1)

# 协议与方法的互转辅助函数
old = """/** 十六进制文本与数值互转（Modbus 报文里按十六进制填写）。 */"""
if old not in s:
    old = """/** 协议字段按十六进制显示：固定字节数、补零、大写（Modbus 报文里就是十六进制）。 */"""
new = """/** 协议 → 内部方法名：使用者选协议，内部落到具体方法。 */
QString methodOfProtocol(const QString &protocol)
{
    if (protocol == QStringLiteral("artnetDmx") || protocol == QStringLiteral("rawHex"))
        return protocol;
    return QStringLiteral("writeMultipleRegisters");   // Modbus：写多个寄存器
}

/** 内部方法名 → 协议：属性页显示用。 */
QString protocolOfMethod(const QString &method)
{
    if (method == QStringLiteral("artnetDmx") || method == QStringLiteral("rawHex"))
        return method;
    return QStringLiteral("writeMultipleRegisters");
}

/** 协议字段按十六进制显示：固定字节数、补零、大写（Modbus 报文里就是十六进制）。 */"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('ui ok')
