#ifndef LS_CONTROL_H
#define LS_CONTROL_H

#include "Interfaces.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QWebSocket>
#include <QWebSocketServer>

namespace ls {

/** showctl/1 行 JSON 编解码。 */
ControlRequest parseControlRequest(const QByteArray &line, bool *ok = nullptr, QString *error = nullptr);
QByteArray buildControlResponse(const ControlResponse &response);

/** 基于 TCP 的外部控制服务。 */
class TcpControlServer : public IControlServer {
    Q_OBJECT
public:
    explicit TcpControlServer(QObject *parent = nullptr);

    QString protocol() const override { return QStringLiteral("tcp"); }
    bool start() override;
    void stop() override;
    bool isRunning() const override { return m_server.isListening(); }
    QString endpoint() const override;
    void reply(const ControlResponse &response) override;
    void configure(const QString &host, quint16 port);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();

private:
    QTcpServer m_server;
    QList<QTcpSocket *> m_clients;
    QHash<int, QTcpSocket *> m_pending;
    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 19000;
};

/** 基于 UDP 的外部控制服务。 */
class UdpControlServer : public IControlServer {
    Q_OBJECT
public:
    explicit UdpControlServer(QObject *parent = nullptr);

    QString protocol() const override { return QStringLiteral("udp"); }
    bool start() override;
    void stop() override;
    bool isRunning() const override { return m_open; }
    QString endpoint() const override;
    void reply(const ControlResponse &response) override;
    void configure(const QString &host, quint16 port);

private slots:
    void onReadyRead();

private:
    QUdpSocket m_socket;
    QHash<int, QPair<QHostAddress, quint16>> m_pending;
    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 19001;
    bool m_open = false;
};

/** 基于 WebSocket 的外部控制服务。 */
class WsControlServer : public IControlServer {
    Q_OBJECT
public:
    explicit WsControlServer(QObject *parent = nullptr);
    ~WsControlServer() override;

    QString protocol() const override { return QStringLiteral("websocket"); }
    bool start() override;
    void stop() override;
    bool isRunning() const override { return m_server && m_server->isListening(); }
    QString endpoint() const override;
    void reply(const ControlResponse &response) override;
    void configure(const QString &host, quint16 port);

private slots:
    void onNewConnection();
    void onTextMessage(const QString &message);

private:
    QWebSocketServer *m_server = nullptr;
    QList<QWebSocket *> m_clients;
    QHash<int, QWebSocket *> m_pending;
    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 19002;
};

} // namespace ls

#endif // LS_CONTROL_H
