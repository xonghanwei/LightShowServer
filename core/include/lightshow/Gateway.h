#ifndef LS_GATEWAY_H
#define LS_GATEWAY_H

#include "Interfaces.h"

#include <QJsonObject>
#include <QVector>

namespace ls {

/** 控制点表单点：事件 targetPoint 到 Modbus 寄存器/线圈的唯一映射。 */
struct ControlPointSpec {
    QString name;
    IoKind kind = IoKind::DI;
    int address = 0;
    QString port;                       // 空=上联；非空=同名下联 AI/AO/DI/DO 端口
    bool writable = false;
    double scale = 1.0;
    double offset = 0.0;
    QString unit;
    IoDataType dataType = IoDataType::U16;
    IoWordOrder wordOrder = IoWordOrder::Abcd;
    int blockRegisters = 1;             // 连续寄存器块长度；字符串数据点设为 stringRegisters（默认 64）
    int bitIndex = 0;
    int decimals = -1;
    double deadband = 0.0;
    QString category;
    QStringList tags;

    int registerCount() const;
    bool isBitType() const { return dataType == IoDataType::Bit; }
    bool isDigital() const { return kind == IoKind::DI || kind == IoKind::DO; }
    bool isWritableKind() const { return kind == IoKind::DO || kind == IoKind::AO; }

    double toEngineering(quint64 raw, bool *ok = nullptr) const;
    quint64 toRaw(double engineering, bool *ok = nullptr) const;

    QJsonObject toJson() const;
    static ControlPointSpec fromJson(const QJsonObject &obj);
};

/** 控制点表：与参考项目 ServerIoSpec 语义一致。 */
class ControlPointTable {
public:
    bool enabled = false;
    QString transport = QStringLiteral("uplink");
    int slaveId = 1;
    int timeoutMs = 1000;
    int intervalMs = 5000;
    QVector<ControlPointSpec> points;

    bool usable() const { return enabled && !points.isEmpty(); }
    const ControlPointSpec *findPoint(const QString &name) const;

    QJsonObject toJson() const;
    static ControlPointTable fromJson(const QJsonObject &obj);
};

/** 合并点表：同名点位按 overrideExisting 决定是保留目标点还是采用来源点。 */
void mergeControlPointTable(ControlPointTable *target, const ControlPointTable &source,
                            bool overrideExisting = false);

/** 网关配置（对应 gateways[]）。 */
struct GatewaySpec {
    QString id;
    QString name;
    int number = 1;
    bool enabled = true;
    QString protocol = QStringLiteral("Modbus TCP");
    QString uplinkType;
    QVariantMap uplinkParams;
    QList<QVariantMap> downlinkPorts;
    QStringList pointTablePlugins;      // 点表插件 id 或文件路径，按顺序加载（后者覆盖前者）
    ControlPointTable table;

    QJsonObject toJson() const;
    static GatewaySpec fromJson(const QJsonObject &obj);
};

/** Modbus 帧工具（MBAP / RTU），与 CommunicationTool::ServerIo 语义一致。 */
QByteArray buildModbusTcpFrame(quint16 transactionId, quint8 slaveId, quint8 functionCode,
                               quint16 address, quint16 valueOrCount,
                               const QVector<quint16> &registers = {});
QByteArray buildModbusRtuFrame(quint8 slaveId, quint8 functionCode, quint16 address,
                               quint16 valueOrCount, const QVector<quint16> &registers = {});
quint16 modbusCrc16(const QByteArray &data);

/**
 * ArtNet 3 的 ArtDMX 报文：
 * "Art-Net\0" + OpCode(0x5000, 小端) + 协议版本(14, 大端) + Sequence + Physical
 * + SubUni + Net + Length(大端) + Data。
 * data 为空时长度字段为 0（数据段留空，由外部输入）。
 */
QByteArray buildArtNetDmxPacket(quint8 sequence, quint8 physical, quint8 subUni, quint8 net,
                                 const QByteArray &data);

struct ModbusReadResult {
    int code = Ok;
    quint64 raw = 0;
    QVector<quint16> registers;
};
ModbusReadResult parseModbusTcpResponse(const QByteArray &frame, quint16 transactionId,
                                        quint8 expectedFunctionCode, int expectedRegisters);

/** 将原始值按数据类型与字序拆成寄存器。 */
QVector<quint16> registersFromRaw(quint64 raw, IoDataType type, IoWordOrder order);
quint64 rawFromRegisters(const QVector<quint16> &registers, IoDataType type, IoWordOrder order);
quint8 functionCodeForRead(const ControlPointSpec &point);
quint8 functionCodeForWrite(const ControlPointSpec &point, bool singleRegister);

/** Modbus 网关默认实现。 */
class ModbusGateway : public IGateway {
    Q_OBJECT
public:
    explicit ModbusGateway(QObject *parent = nullptr);

    QString id() const override { return m_spec.id; }
    QString name() const override { return m_spec.name; }
    QString protocol() const override { return m_spec.protocol; }
    bool isEnabled() const override { return m_spec.enabled; }
    bool open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    CommandResult submit(const CommandRequest &request) override;

    void applySpec(const GatewaySpec &spec);
    GatewaySpec spec() const { return m_spec; }
    ControlPointTable *pointTable() { return &m_spec.table; }
    void setAdapter(IProtocolAdapter *adapter) { m_adapter = adapter; }

private:
    GatewaySpec m_spec;
    IProtocolAdapter *m_adapter = nullptr; // 不拥有
    bool m_open = false;
    quint16 m_transactionId = 0;
    QByteArray m_lastFrame;

    friend class GatewayTestAccess;
};

/** 测试/回环网关：记录请求而不实际发送。 */
class MockGateway : public IGateway {
    Q_OBJECT
public:
    explicit MockGateway(QObject *parent = nullptr);

    QString id() const override { return m_id; }
    QString name() const override { return m_name; }
    QString protocol() const override { return QStringLiteral("mock"); }
    bool isEnabled() const override { return true; }
    bool open() override;
    void close() override;
    bool isOpen() const override { return m_open; }
    CommandResult submit(const CommandRequest &request) override;

    void setId(const QString &id) { m_id = id; }
    void setName(const QString &name) { m_name = name; }
    QList<CommandRequest> requests() const { return m_requests; }
    void clearRequests() { m_requests.clear(); }

private:
    QString m_id;
    QString m_name;
    bool m_open = false;
    QList<CommandRequest> m_requests;
};

} // namespace ls

#endif // LS_GATEWAY_H
