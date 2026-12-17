#ifndef LS_PROTOCOL_H
#define LS_PROTOCOL_H

#include "Interfaces.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QWebSocket>
#include <QWebSocketServer>

#ifdef LS_HAS_MQTT
#include <QtMqtt/QMqttClient>
#endif

namespace ls {

/** TCP 适配器：Client 连接或 Server 监听，Server 模式广播。 */
class TcpAdapter : public IProtocolAdapter {
    Q_OBJECT
public:
    explicit TcpAdapter(QObject *parent = nullptr);
    ~TcpAdapter() override;

    QString protocol() const override { return QStringLiteral("tcp"); }
    bool open(const QString &host, quint16 port, bool serverMode) override;
    void close() override;
    bool isOpen() const override;
    bool send(const QByteArray &data) override;

private slots:
    void onReadyRead();
    void onNewConnection();
    void onDisconnected();

private:
    QTcpSocket *m_socket = nullptr;
    QTcpServer *m_server = nullptr;
    QList<QTcpSocket *> m_clients;
    QString m_host;
    quint16 m_port = 0;
    bool m_serverMode = false;
};

/** UDP 适配器。 */
class UdpAdapter : public IProtocolAdapter {
    Q_OBJECT
public:
    explicit UdpAdapter(QObject *parent = nullptr);

    QString protocol() const override { return QStringLiteral("udp"); }
    bool open(const QString &host, quint16 port, bool serverMode) override;
    void close() override;
    bool isOpen() const override { return m_open; }
    bool send(const QByteArray &data) override;

private slots:
    void onReadyRead();

private:
    QUdpSocket m_socket;
    QString m_host;
    quint16 m_port = 0;
    bool m_open = false;
};

/** WebSocket 适配器（Qt6 WebSockets）。 */
class WsAdapter : public IProtocolAdapter {
    Q_OBJECT
public:
    explicit WsAdapter(QObject *parent = nullptr);
    ~WsAdapter() override;

    QString protocol() const override { return QStringLiteral("websocket"); }
    bool open(const QString &host, quint16 port, bool serverMode) override;
    void close() override;
    bool isOpen() const override;
    bool send(const QByteArray &data) override;

private slots:
    void onConnected();
    void onDisconnected();
    void onTextMessage(const QString &message);
    void onBinaryMessage(const QByteArray &message);
    void onNewConnection();

private:
    QWebSocket *m_socket = nullptr;
    QWebSocketServer *m_server = nullptr;
    QList<QWebSocket *> m_clients;
    QString m_host;
    quint16 m_port = 0;
    bool m_serverMode = false;
};

#ifdef LS_HAS_MQTT
/** MQTT 适配器：主题 <topic>/down 发送，<topic>/up 接收。 */
class MqttAdapter : public IProtocolAdapter {
    Q_OBJECT
public:
    explicit MqttAdapter(QObject *parent = nullptr);

    QString protocol() const override { return QStringLiteral("mqtt"); }
    bool open(const QString &host, quint16 port, bool serverMode) override;
    void close() override;
    bool isOpen() const override;
    bool send(const QByteArray &data) override;
    void setTopic(const QString &topic) { m_topic = topic; }
    /** 账号密码：匿名连接时留空即可。 */
    void setCredentials(const QString &username, const QString &password);

private slots:
    void onConnected();
    void onMessageReceived(const QByteArray &message, const QMqttTopicName &topic);

private:
    QMqttClient m_client;
    QString m_topic = QStringLiteral("lightshow");
};
#endif

/** URL 解析：tcp://host:port / udp://... / ws://... / mqtt://... */
struct Endpoint {
    QString protocol;
    QString host;
    quint16 port = 0;
    QString path;
};
Endpoint parseEndpoint(const QString &url, bool *ok = nullptr);

} // namespace ls

#endif // LS_PROTOCOL_H
