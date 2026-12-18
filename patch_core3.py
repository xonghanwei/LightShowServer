p = 'core/src/EventMethod.cpp'
s = open(p, encoding='utf-8').read()

# core：为没有 Modbus 方法的事件类型（内置类型）补一个写多个寄存器的方法
old = """    {
        // 通用方法用固定槽位（自动分配到前 20 个里的空位）。"""
new = """    {
        // Modbus「写多个寄存器」(FC16)：所有类型都要能用 Modbus 协议。
        // 插件类型自带同名方法（字段与取值约束更全），不覆盖。
        if (!registry.contains(typeId, QStringLiteral("writeMultipleRegisters"))) {
            QVariantMap p;
            p.insert(QStringLiteral("slave"), pInt(0, 247, false, QVariant()));
            p.insert(QStringLiteral("function"), pInt(0, 255, false, 16));
            p.insert(QStringLiteral("address"), pInt(0, 65535, false, 1));
            p.insert(QStringLiteral("value"), pInt(0, 65535, false, 0));
            p.insert(QStringLiteral("transport"), pInt(0, 255, false, 16));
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
            binding.transportExpr = QStringLiteral("params.transport");
            binding.blockWrite = true;
            spec.bindings.append(binding);
            registry.registerMethod(typeId, spec);
        }
    }
    {
        // 通用方法用固定槽位（自动分配到前 20 个里的空位）。"""
assert old in s
s = s.replace(old, new, 1)
open(p, 'w', encoding='utf-8', newline='').write(s)
print('ok')
