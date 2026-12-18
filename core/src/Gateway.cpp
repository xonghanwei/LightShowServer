#include "lightshow/Gateway.h"

#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ls {
namespace {

quint16 be16(const QByteArray &data, int pos)
{
    return static_cast<quint16>((static_cast<quint8>(data.at(pos)) << 8)
                                | static_cast<quint8>(data.at(pos + 1)));
}

void appendBe16(QByteArray &out, quint16 value)
{
    out.append(static_cast<char>(value >> 8));
    out.append(static_cast<char>(value & 0xFF));
}

} // namespace

int ControlPointSpec::registerCount() const
{
    int perElement = 1;
    switch (dataType) {
    case IoDataType::U32:
    case IoDataType::I32:
    case IoDataType::F32:
        perElement = 2;
        break;
    case IoDataType::F64:
        perElement = 4;
        break;
    default:
        break;
    }
    return perElement * qMax(1, blockRegisters);
}

double ControlPointSpec::toEngineering(quint64 raw, bool *ok) const
{
    double value = 0.0;
    switch (dataType) {
    case IoDataType::Bit:
        value = static_cast<double>((raw >> bitIndex) & 1ULL);
        break;
    case IoDataType::U16:
        value = static_cast<double>(static_cast<quint16>(raw));
        break;
    case IoDataType::I16:
        value = static_cast<double>(static_cast<qint16>(static_cast<quint16>(raw)));
        break;
    case IoDataType::U32:
        value = static_cast<double>(static_cast<quint32>(raw));
        break;
    case IoDataType::I32:
        value = static_cast<double>(static_cast<qint32>(static_cast<quint32>(raw)));
        break;
    case IoDataType::F32: {
        const quint32 bits = static_cast<quint32>(raw);
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        value = static_cast<double>(f);
        break;
    }
    case IoDataType::F64: {
        double d = 0.0;
        std::memcpy(&d, &raw, sizeof(d));
        value = d;
        break;
    }
    }
    if (ok) *ok = true;
    return value * scale + offset;
}

quint64 ControlPointSpec::toRaw(double engineering, bool *ok) const
{
    const double value = (engineering - offset) / (scale == 0.0 ? 1.0 : scale);
    switch (dataType) {
    case IoDataType::Bit: {
        if (ok) *ok = true;
        return value != 0.0 ? (1ULL << qMin(bitIndex, 15)) : 0ULL;
    }
    case IoDataType::U16: {
        if (value < 0.0 || value > 65535.0 || std::isnan(value)) { if (ok) *ok = false; return 0; }
        if (ok) *ok = true;
        return static_cast<quint64>(qRound(value));
    }
    case IoDataType::I16: {
        if (value < -32768.0 || value > 32767.0 || std::isnan(value)) { if (ok) *ok = false; return 0; }
        if (ok) *ok = true;
        return static_cast<quint64>(static_cast<quint16>(static_cast<qint16>(qRound(value))));
    }
    case IoDataType::U32: {
        if (value < 0.0 || value > 4294967295.0 || std::isnan(value)) { if (ok) *ok = false; return 0; }
        if (ok) *ok = true;
        return static_cast<quint64>(static_cast<quint32>(qRound(value)));
    }
    case IoDataType::I32: {
        if (value < -2147483648.0 || value > 2147483647.0 || std::isnan(value)) { if (ok) *ok = false; return 0; }
        if (ok) *ok = true;
        return static_cast<quint64>(static_cast<quint32>(static_cast<qint32>(qRound(value))));
    }
    case IoDataType::F32: {
        if (ok) *ok = true;
        const float f = static_cast<float>(value);
        quint32 bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    }
    case IoDataType::F64: {
        if (ok) *ok = true;
        quint64 bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
    }
    if (ok) *ok = false;
    return 0;
}

QJsonObject ControlPointSpec::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("kind"), ioKindToString(kind));
    obj.insert(QStringLiteral("address"), address);
    if (!port.isEmpty()) obj.insert(QStringLiteral("port"), port);
    obj.insert(QStringLiteral("writable"), writable);
    obj.insert(QStringLiteral("scale"), scale);
    obj.insert(QStringLiteral("offset"), offset);
    if (!unit.isEmpty()) obj.insert(QStringLiteral("unit"), unit);
    obj.insert(QStringLiteral("dataType"), ioDataTypeToString(dataType));
    obj.insert(QStringLiteral("wordOrder"), ioWordOrderToString(wordOrder));
    if (blockRegisters > 1)
        obj.insert(QStringLiteral("stringRegisters"), blockRegisters);
    obj.insert(QStringLiteral("bitIndex"), bitIndex);
    obj.insert(QStringLiteral("decimals"), decimals);
    obj.insert(QStringLiteral("deadband"), deadband);
    if (!category.isEmpty()) obj.insert(QStringLiteral("category"), category);
    if (!tags.isEmpty()) obj.insert(QStringLiteral("tags"), QJsonArray::fromStringList(tags));
    return obj;
}

ControlPointSpec ControlPointSpec::fromJson(const QJsonObject &obj)
{
    ControlPointSpec p;
    p.name = obj.value(QStringLiteral("name")).toString().trimmed();
    bool ok = false;
    p.kind = ioKindFromString(obj.value(QStringLiteral("kind")).toString(), &ok);
    if (!ok) return p; // 非法 kind：交由调用方跳过
    p.address = qBound(0, obj.value(QStringLiteral("address")).toInt(0), 65535);
    p.port = obj.value(QStringLiteral("port")).toString().trimmed();
    p.writable = obj.value(QStringLiteral("writable")).toBool(false);
    p.scale = obj.value(QStringLiteral("scale")).toDouble(1.0);
    if (p.scale == 0.0) p.scale = 1.0;
    p.offset = obj.value(QStringLiteral("offset")).toDouble(0.0);
    p.unit = obj.value(QStringLiteral("unit")).toString();
    p.dataType = ioDataTypeFromString(obj.value(QStringLiteral("dataType")).toString(QStringLiteral("u16")), &ok);
    if (!ok) { p.dataType = IoDataType::U16; }
    p.wordOrder = ioWordOrderFromString(obj.value(QStringLiteral("wordOrder")).toString(QStringLiteral("ABCD")), &ok);
    if (!ok) p.wordOrder = IoWordOrder::Abcd;
    const int block = obj.value(QStringLiteral("stringRegisters"))
                         .toInt(obj.value(QStringLiteral("blockRegisters")).toInt(1));
    p.blockRegisters = qBound(1, block, 1024);
    p.bitIndex = qBound(0, obj.value(QStringLiteral("bitIndex")).toInt(0), 15);
    p.decimals = qBound(-1, obj.value(QStringLiteral("decimals")).toInt(-1), 6);
    p.deadband = qMax(0.0, obj.value(QStringLiteral("deadband")).toDouble(0.0));
    p.category = obj.value(QStringLiteral("category")).toString();
    const QJsonArray tags = obj.value(QStringLiteral("tags")).toArray();
    for (const QJsonValue &tag : tags)
        p.tags.append(tag.toString());
    return p;
}

const ControlPointSpec *ControlPointTable::findPoint(const QString &name) const
{
    for (const ControlPointSpec &point : points) {
        if (point.name == name)
            return &point;
    }
    return nullptr;
}

QJsonObject ControlPointTable::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("enabled"), enabled);
    obj.insert(QStringLiteral("transport"), transport);
    obj.insert(QStringLiteral("slaveId"), slaveId);
    obj.insert(QStringLiteral("timeoutMs"), timeoutMs);
    obj.insert(QStringLiteral("intervalMs"), intervalMs);
    QJsonArray array;
    for (const ControlPointSpec &point : points)
        array.append(point.toJson());
    obj.insert(QStringLiteral("points"), array);
    return obj;
}

ControlPointTable ControlPointTable::fromJson(const QJsonObject &obj)
{
    ControlPointTable table;
    if (obj.isEmpty())
        return table;
    table.enabled = obj.value(QStringLiteral("enabled")).toBool(false);
    table.transport = obj.value(QStringLiteral("transport")).toString(QStringLiteral("uplink"));
    table.slaveId = qBound(1, obj.value(QStringLiteral("slaveId")).toInt(1), 247);
    table.timeoutMs = obj.value(QStringLiteral("timeoutMs")).toInt(1000);
    if (table.timeoutMs <= 0) table.timeoutMs = 1000;
    table.intervalMs = qBound(500, obj.value(QStringLiteral("intervalMs")).toInt(5000), 60000);
    const QJsonArray points = obj.value(QStringLiteral("points")).toArray();
    for (const QJsonValue &value : points) {
        const ControlPointSpec point = ControlPointSpec::fromJson(value.toObject());
        if (point.name.isEmpty() || !table.findPoint(point.name))
            table.points.append(point);
    }
    return table;
}

void mergeControlPointTable(ControlPointTable *target, const ControlPointTable &source,
                            bool overrideExisting)
{
    if (!target)
        return;
    if (source.enabled) {
        target->enabled = true;
        target->transport = source.transport;
        target->slaveId = source.slaveId;
        target->timeoutMs = source.timeoutMs;
        target->intervalMs = source.intervalMs;
    }
    for (const ControlPointSpec &point : source.points) {
        if (point.name.isEmpty())
            continue;
        ControlPointSpec *existing = nullptr;
        for (ControlPointSpec &candidate : target->points) {
            if (candidate.name == point.name) { existing = &candidate; break; }
        }
        if (!existing)
            target->points.append(point);
        else if (overrideExisting)
            *existing = point;
    }
}

QJsonObject GatewaySpec::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("number"), number);
    obj.insert(QStringLiteral("enabled"), enabled);
    obj.insert(QStringLiteral("protocol"), protocol);
    if (!uplinkType.isEmpty()) obj.insert(QStringLiteral("uplinkType"), uplinkType);
    if (!uplinkParams.isEmpty()) obj.insert(QStringLiteral("uplinkParams"), QJsonObject::fromVariantMap(uplinkParams));
    QJsonArray ports;
    for (const QVariantMap &port : downlinkPorts)
        ports.append(QJsonObject::fromVariantMap(port));
    obj.insert(QStringLiteral("downlinkPorts"), ports);
    if (!pointTablePlugins.isEmpty())
        obj.insert(QStringLiteral("pointTablePlugins"), QJsonArray::fromStringList(pointTablePlugins));
    obj.insert(QStringLiteral("io"), table.toJson());
    return obj;
}

GatewaySpec GatewaySpec::fromJson(const QJsonObject &obj)
{
    GatewaySpec spec;
    spec.id = obj.value(QStringLiteral("id")).toString(obj.value(QStringLiteral("sn")).toString());
    spec.name = obj.value(QStringLiteral("name")).toString();
    spec.number = obj.value(QStringLiteral("number")).toInt(obj.value(QStringLiteral("id")).toInt(1));
    spec.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    spec.protocol = obj.value(QStringLiteral("protocol")).toString(QStringLiteral("Modbus TCP"));
    spec.uplinkType = obj.value(QStringLiteral("uplinkType")).toString();
    spec.uplinkParams = obj.value(QStringLiteral("uplinkParams")).toObject().toVariantMap();
    const QJsonArray ports = obj.value(QStringLiteral("downlinkPorts")).toArray();
    for (const QJsonValue &port : ports)
        spec.downlinkPorts.append(port.toObject().toVariantMap());
    if (obj.contains(QStringLiteral("pointTablePlugins"))) {
        const QJsonArray pluginArray = obj.value(QStringLiteral("pointTablePlugins")).toArray();
        for (const QJsonValue &plugin : pluginArray)
            spec.pointTablePlugins << plugin.toString();
    } else if (obj.contains(QStringLiteral("pointTablePlugin")))
        spec.pointTablePlugins << obj.value(QStringLiteral("pointTablePlugin")).toString();
    spec.pointTablePlugins.removeAll(QString());
    spec.table = ControlPointTable::fromJson(obj.value(QStringLiteral("io")).toObject());
    return spec;
}

quint16 modbusCrc16(const QByteArray &data)

{
    quint16 crc = 0xFFFF;
    for (char byte : data) {
        crc ^= static_cast<quint8>(byte);
        for (int i = 0; i < 8; ++i) {
            if (crc & 1)
                crc = static_cast<quint16>((crc >> 1) ^ 0xA001);
            else
                crc = static_cast<quint16>(crc >> 1);
        }
    }
    return crc;
}

QByteArray buildModbusTcpFrame(quint16 transactionId, quint8 slaveId, quint8 functionCode,
                               quint16 address, quint16 valueOrCount, const QVector<quint16> &registers)
{
    QByteArray pdu;
    pdu.append(static_cast<char>(functionCode));
    appendBe16(pdu, address);
    if (functionCode == 0x10 || functionCode == 0x0F) {
        appendBe16(pdu, valueOrCount);
        pdu.append(static_cast<char>(functionCode == 0x10 ? registers.size() * 2 : (registers.size() + 7) / 8));
        if (functionCode == 0x10) {
            for (quint16 reg : registers)
                appendBe16(pdu, reg);
        } else {
            quint8 bits = 0;
            int bit = 0;
            for (quint16 reg : registers) {
                if (reg != 0) bits |= static_cast<quint8>(1 << bit);
                if (++bit == 8) { pdu.append(static_cast<char>(bits)); bits = 0; bit = 0; }
            }
            if (bit != 0) pdu.append(static_cast<char>(bits));
        }
    } else {
        appendBe16(pdu, valueOrCount);
    }

    QByteArray frame;
    appendBe16(frame, transactionId);
    appendBe16(frame, 0); // 协议标识
    appendBe16(frame, static_cast<quint16>(1 + pdu.size()));
    frame.append(static_cast<char>(slaveId));
    frame.append(pdu);
    return frame;
}

QByteArray buildModbusRtuFrame(quint8 slaveId, quint8 functionCode, quint16 address,
                               quint16 valueOrCount, const QVector<quint16> &registers)
{
    QByteArray frame = buildModbusTcpFrame(0, slaveId, functionCode, address, valueOrCount, registers);
    frame.remove(0, 6); // 去掉 6 字节 MBAP，只保留 unit + PDU
    const quint16 crc = modbusCrc16(frame);
    frame.append(static_cast<char>(crc & 0xFF));
    frame.append(static_cast<char>(crc >> 8));
    return frame;
}

quint16 byteSwap16Value(quint16 v) { return static_cast<quint16>((v << 8) | (v >> 8)); }

QByteArray buildArtNetDmxPacket(quint8 sequence, quint8 physical, quint8 subUni, quint8 net,
                                 const QByteArray &data)
{
    // ArtNet 3 的 ArtDMX 报文：
    // "Art-Net\0" | OpCode 0x5000（小端）| 协议版本 14（大端）| Sequence | Physical
    // | SubUni | Net | Length（大端）| Data
    QByteArray packet;
    packet.append("Art-Net", 8);
    packet.append(static_cast<char>(0x00));
    packet.append(static_cast<char>(0x50));
    packet.append(static_cast<char>(0x00));
    packet.append(static_cast<char>(14));
    packet.append(static_cast<char>(sequence));
    packet.append(static_cast<char>(physical));
    packet.append(static_cast<char>(subUni));
    packet.append(static_cast<char>(net));
    const int length = data.size();
    packet.append(static_cast<char>((length >> 8) & 0xFF));
    packet.append(static_cast<char>(length & 0xFF));
    packet.append(data);
    return packet;
}

QVector<quint16> registersFromRaw(quint64 raw, IoDataType type, IoWordOrder order)
{
    const int count = (type == IoDataType::U32 || type == IoDataType::I32 || type == IoDataType::F32) ? 2
                    : (type == IoDataType::F64) ? 4 : 1;
    QVector<quint16> words;
    words.reserve(count);
    for (int i = count - 1; i >= 0; --i)
        words.append(static_cast<quint16>((raw >> (i * 16)) & 0xFFFF));
    // words 现在为 [高字 ... 低字]，按字序重排
    QVector<quint16> out = words;
    switch (order) {
    case IoWordOrder::Abcd:
        break;
    case IoWordOrder::Cdab:
        std::reverse(out.begin(), out.end());
        break;
    case IoWordOrder::Badc:
        for (quint16 &w : out) w = byteSwap16Value(w);
        break;
    case IoWordOrder::Dcba:
        for (quint16 &w : out) w = byteSwap16Value(w);
        std::reverse(out.begin(), out.end());
        break;
    }
    return out;
}

quint64 rawFromRegisters(const QVector<quint16> &registers, IoDataType type, IoWordOrder order)
{
    if (registers.isEmpty())
        return 0;
    QVector<quint16> words = registers;
    if (order == IoWordOrder::Cdab || order == IoWordOrder::Dcba)
        std::reverse(words.begin(), words.end());
    if (order == IoWordOrder::Badc || order == IoWordOrder::Dcba) {
        for (quint16 &w : words) w = byteSwap16Value(w);
    }
    quint64 raw = 0;
    for (quint16 w : words)
        raw = (raw << 16) | w;
    if (type == IoDataType::F64 && words.size() < 4)
        return 0;
    return raw;
}

quint8 functionCodeForRead(const ControlPointSpec &point)
{
    switch (point.kind) {
    case IoKind::DI: return 0x02;
    case IoKind::DO: return 0x01;
    case IoKind::AI: return 0x04;
    case IoKind::AO: return 0x03;
    }
    return 0x03;
}

quint8 functionCodeForWrite(const ControlPointSpec &point, bool singleRegister)
{
    switch (point.kind) {
    case IoKind::DI: return 0;
    case IoKind::DO: return 0x05;
    case IoKind::AI: return 0;
    case IoKind::AO: return singleRegister ? 0x06 : 0x10;
    }
    return 0;
}

ModbusReadResult parseModbusTcpResponse(const QByteArray &frame, quint16 transactionId,
                                        quint8 expectedFunctionCode, int expectedRegisters)
{
    ModbusReadResult result;
    if (frame.size() < 9) { result.code = GwBadFrame; return result; }
    if (be16(frame, 0) != transactionId || be16(frame, 2) != 0) { result.code = GwBadFrame; return result; }
    const quint8 functionCode = static_cast<quint8>(frame.at(7)) & 0x7F;
    const bool exception = (static_cast<quint8>(frame.at(7)) & 0x80) != 0;
    if (exception || functionCode != expectedFunctionCode) { result.code = GwBadFrame; return result; }

    if (expectedFunctionCode == 0x03 || expectedFunctionCode == 0x04) {
        const int byteCount = static_cast<quint8>(frame.at(8));
        if (byteCount < 2 || frame.size() < 9 + byteCount) { result.code = GwBadFrame; return result; }
        for (int i = 0; i + 1 < byteCount; i += 2)
            result.registers.append(be16(frame, 9 + i));
        result.raw = rawFromRegisters(result.registers, IoDataType::U16, IoWordOrder::Abcd);
    } else if (expectedFunctionCode == 0x01 || expectedFunctionCode == 0x02) {
        const int byteCount = static_cast<quint8>(frame.at(8));
        if (frame.size() < 9 + byteCount) { result.code = GwBadFrame; return result; }
        result.raw = byteCount > 0 ? static_cast<quint8>(frame.at(9)) : 0;
    } else {
        result.raw = be16(frame, 8);
    }
    Q_UNUSED(expectedRegisters)
    return result;
}

ModbusGateway::ModbusGateway(QObject *parent)
    : IGateway(parent)
{
}

void ModbusGateway::applySpec(const GatewaySpec &spec)
{
    m_spec = spec;
}

bool ModbusGateway::open()
{
    if (!m_spec.enabled)
        return false;
    if (!m_open) {
        m_open = true;
        emit openChanged(true);
    }
    return true;
}

void ModbusGateway::close()
{
    if (!m_open)
        return;
    m_open = false;
    emit openChanged(false);
}

CommandResult ModbusGateway::submit(const CommandRequest &request)
{
    CommandResult result;
    if (!m_open) { result.code = GwGatewayUnavailable; return result; }

    // 原始报文（ArtNet / 通用十六进制）：直接发送，不经过点位与 Modbus 组帧。
    if (!request.rawFrame.isEmpty()) {
        m_lastFrame = request.rawFrame;
        if (m_adapter && !m_adapter->send(m_lastFrame)) {
            result.code = GwGatewayUnavailable;
            return result;
        }
        result.frame = m_lastFrame;
        emit commandCompleted(result);
        return result;
    }

    const ControlPointSpec *point = m_spec.table.findPoint(request.point);
    if (!point) { result.code = GwPointNotFound; return result; }
    if ((request.action == PointAction::Write || request.action == PointAction::Pulse) && !point->writable) {
        result.code = GwPointReadOnly;
        return result;
    }

    m_transactionId = static_cast<quint16>((m_transactionId + 1) & 0xFFFF);
    if (m_transactionId == 0) m_transactionId = 1;

    quint8 fc = 0;
    QVector<quint16> registers;
    quint16 valueOrCount = 0;

    if (request.action == PointAction::Read) {
        fc = functionCodeForRead(*point);
        if (fc == 0) { result.code = GwBadFrame; return result; }
        valueOrCount = point->isBitType() ? 1 : static_cast<quint16>(point->registerCount());
    } else if (!request.registers.isEmpty()) {
        // 字符串/多点块写：寄存器已按高字节在前编码，直接 FC10 下发。
        if (point->kind != IoKind::AO || request.registers.size() > point->registerCount()) {
            result.code = GwBadFrame;
            return result;
        }
        registers = request.registers;
        fc = functionCodeForWrite(*point, false);
        if (fc != 0x10) { result.code = GwPointReadOnly; return result; }
        valueOrCount = static_cast<quint16>(registers.size());
    } else {
        if (!point->isWritableKind()) { result.code = GwPointReadOnly; return result; }
        bool ok = false;
        quint64 raw = request.raw.isNull()
                    ? point->toRaw(request.value.toDouble(), &ok)
                    : request.raw.toULongLong(&ok);
        if (!ok) { result.code = GwBadFrame; return result; }
        registers = registersFromRaw(raw, point->dataType, point->wordOrder);
        const bool single = registers.size() == 1;
        fc = functionCodeForWrite(*point, single);
        if (fc == 0) { result.code = GwPointReadOnly; return result; }
        if (point->isDigital()) {
            valueOrCount = registers.isEmpty() || registers.first() == 0 ? 0x0000 : 0xFF00;
        } else if (single) {
            valueOrCount = registers.value(0, 0);
        } else {
            valueOrCount = static_cast<quint16>(registers.size());
        }
    }

    // 起始地址：协议级配置（request.address）优先，否则用点位地址。
    const quint16 address = request.address >= 0
                                ? static_cast<quint16>(request.address)
                                : static_cast<quint16>(point->address);
    // 从机地址：协议级配置（request.slaveId）优先，否则用点表里的地址。
    const quint8 slave = request.slaveId >= 0
                             ? static_cast<quint8>(request.slaveId)
                             : static_cast<quint8>(m_spec.table.slaveId);
    // 功能码：协议级配置（request.functionCode）优先，否则按点位类型推导。
    const quint8 functionCode = request.functionCode > 0
                                    ? static_cast<quint8>(request.functionCode)
                                    : fc;
    // 帧格式：事件可指定协议（Modbus TCP / Modbus RTU），否则用网关配置的协议。
    const QString transport = request.transport.isEmpty() ? m_spec.protocol : request.transport;
    if (transport.compare(QStringLiteral("Modbus RTU"), Qt::CaseInsensitive) == 0) {
        // RTU 帧：无 MBAP 头，末尾带 CRC16。
        m_lastFrame = buildModbusRtuFrame(slave, functionCode, address, valueOrCount, registers);
    } else {
        m_lastFrame = buildModbusTcpFrame(m_transactionId, slave, functionCode, address,
                                          valueOrCount, registers);
    }
    if (m_adapter && !m_adapter->send(m_lastFrame)) {
        result.code = GwGatewayUnavailable;
        return result;
    }
    result.frame = m_lastFrame;
    emit commandCompleted(result);
    return result;
}

MockGateway::MockGateway(QObject *parent)
    : IGateway(parent)
{
}

bool MockGateway::open()
{
    m_open = true;
    emit openChanged(true);
    return true;
}

void MockGateway::close()
{
    m_open = false;
    emit openChanged(false);
}

CommandResult MockGateway::submit(const CommandRequest &request)
{
    CommandResult result;
    if (!m_open) {
        result.code = GwGatewayUnavailable;
        return result;
    }
    m_requests.append(request);
    emit commandCompleted(result);
    return result;
}

} // namespace ls
