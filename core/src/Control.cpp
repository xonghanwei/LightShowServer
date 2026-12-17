#include "lightshow/Control.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QHostAddress>

namespace ls {

ControlRequest parseControlRequest(const QByteArray &line, bool *ok, QString *error)
{
    ControlRequest request;
    if (ok) *ok = false;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("JSON 解析失败");
        return request;
    }
    const QJsonObject obj = doc.object();
    request.proto = obj.value(QStringLiteral("proto")).toString();
    if (request.proto != QStringLiteral("showctl/1")) {
        if (error) *error = QStringLiteral("协议版本不支持");
        return request;
    }
    request.type = obj.value(QStringLiteral("type")).toString();
    if (request.type.isEmpty()) {
        if (error) *error = QStringLiteral("缺少 type");
        return request;
    }
    request.seq = obj.value(QStringLiteral("seq")).toInt(0);
    request.data = obj.toVariantMap();
    if (ok) *ok = true;
    return request;
}

QByteArray buildControlResponse(const ControlResponse &response)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("proto"), QStringLiteral("showctl/1"));
    obj.insert(QStringLiteral("type"), QStringLiteral("resp"));
    obj.insert(QStringLiteral("seq"), response.seq);
    obj.insert(QStringLiteral("code"), response.code);
    if (!response.data.isEmpty())
        obj.insert(QStringLiteral("data"), QJsonObject::fromVariantMap(response.data));
    QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    line.append('\n');
    return line;
}

TcpControlServer::TcpControlServer(QObject *parent)
    : IControlServer(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &TcpControlServer::onNewConnection);
}

void TcpControlServer::configure(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
}

bool TcpControlServer::start()
{
    if (m_server.isListening())
        return true;
    const bool ok = m_server.listen(QHostAddress(m_host), m_port);
    return ok;
}

void TcpControlServer::stop()
{
    m_server.close();
    for (QTcpSocket *client : m_clients)
        client->deleteLater();
    m_clients.clear();
    m_pending.clear();
}

QString TcpControlServer::endpoint() const
{
    return QStringLiteral("tcp://%1:%2").arg(m_host).arg(m_port);
}

void TcpControlServer::reply(const ControlResponse &response)
{
    if (auto socket = m_pending.take(response.seq)) {
        if (socket->state() == QAbstractSocket::ConnectedState)
            socket->write(buildControlResponse(response));
    }
}

void TcpControlServer::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *client = m_server.nextPendingConnection();
        m_clients.append(client);
        connect(client, &QTcpSocket::readyRead, this, &TcpControlServer::onReadyRead);
        connect(client, &QTcpSocket::disconnected, this, &TcpControlServer::onDisconnected);
    }
}

void TcpControlServer::onReadyRead()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) return;
    while (socket->canReadLine()) {
        const QByteArray line = socket->readLine().trimmed();
        if (line.isEmpty()) continue;
        bool ok = false;
        QString error;
        const ControlRequest request = parseControlRequest(line, &ok, &error);
        ControlResponse response;
        response.seq = request.seq;
        if (!ok) {
            response.code = ErrControlBadCommand;
            response.data.insert(QStringLiteral("error"), error);
            socket->write(buildControlResponse(response));
            continue;
        }
        m_pending.insert(request.seq, socket);
        emit requestReceived(request);
    }
}

void TcpControlServer::onDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    m_clients.removeAll(socket);
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it.value() == socket) it = m_pending.erase(it);
        else ++it;
    }
}

UdpControlServer::UdpControlServer(QObject *parent)
    : IControlServer(parent)
{
    connect(&m_socket, &QUdpSocket::readyRead, this, &UdpControlServer::onReadyRead);
}

void UdpControlServer::configure(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
}

bool UdpControlServer::start()
{
    if (m_open) return true;
    m_open = m_socket.bind(QHostAddress(m_host), m_port);
    return m_open;
}

void UdpControlServer::stop()
{
    if (m_open) m_socket.close();
    m_open = false;
    m_pending.clear();
}

QString UdpControlServer::endpoint() const
{
    return QStringLiteral("udp://%1:%2").arg(m_host).arg(m_port);
}

void UdpControlServer::reply(const ControlResponse &response)
{
    const auto target = m_pending.take(response.seq);
    m_socket.writeDatagram(buildControlResponse(response), target.first, target.second);
}

void UdpControlServer::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(static_cast<int>(m_socket.pendingDatagramSize()));
        QHostAddress sender;
        quint16 port = 0;
        m_socket.readDatagram(data.data(), data.size(), &sender, &port);
        bool ok = false;
        QString error;
        const ControlRequest request = parseControlRequest(data.trimmed(), &ok, &error);
        ControlResponse response;
        response.seq = request.seq;
        if (!ok) {
            response.code = ErrControlBadCommand;
            response.data.insert(QStringLiteral("error"), error);
            m_socket.writeDatagram(buildControlResponse(response), sender, port);
            continue;
        }
        m_pending.insert(request.seq, qMakePair(sender, port));
        emit requestReceived(request);
    }
}

WsControlServer::WsControlServer(QObject *parent)
    : IControlServer(parent)
{
    m_server = new QWebSocketServer(QStringLiteral("LightShow Control"), QWebSocketServer::NonSecureMode, this);
    connect(m_server, &QWebSocketServer::newConnection, this, &WsControlServer::onNewConnection);
}

WsControlServer::~WsControlServer()
{
    stop();
}

void WsControlServer::configure(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
}

bool WsControlServer::start()
{
    if (m_server->isListening()) return true;
    return m_server->listen(QHostAddress(m_host), m_port);
}

void WsControlServer::stop()
{
    m_server->close();
    for (QWebSocket *client : m_clients)
        client->deleteLater();
    m_clients.clear();
    m_pending.clear();
}

QString WsControlServer::endpoint() const
{
    return QStringLiteral("ws://%1:%2").arg(m_host).arg(m_port);
}

void WsControlServer::reply(const ControlResponse &response)
{
    if (auto client = m_pending.take(response.seq))
        client->sendTextMessage(QString::fromUtf8(buildControlResponse(response).trimmed()));
}

void WsControlServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QWebSocket *client = m_server->nextPendingConnection();
        m_clients.append(client);
        connect(client, &QWebSocket::textMessageReceived, this, &WsControlServer::onTextMessage);
    }
}

void WsControlServer::onTextMessage(const QString &message)
{
    auto *client = qobject_cast<QWebSocket *>(sender());
    bool ok = false;
    QString error;
    const ControlRequest request = parseControlRequest(message.toUtf8(), &ok, &error);
    ControlResponse response;
    response.seq = request.seq;
    if (!ok) {
        response.code = ErrControlBadCommand;
        response.data.insert(QStringLiteral("error"), error);
        client->sendTextMessage(QString::fromUtf8(buildControlResponse(response).trimmed()));
        return;
    }
    m_pending.insert(request.seq, client);
    emit requestReceived(request);
}

} // namespace ls
