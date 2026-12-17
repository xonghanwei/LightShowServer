#include "lightshow/Protocol.h"

#include <QHostAddress>
#include <QUrl>

namespace ls {

Endpoint parseEndpoint(const QString &url, bool *ok)
{
    Endpoint ep;
    const QUrl qurl(url.trimmed());
    if (ok) *ok = false;
    if (!qurl.isValid() || qurl.scheme().isEmpty())
        return ep;
    ep.protocol = qurl.scheme().toLower();
    ep.host = qurl.host();
    ep.port = static_cast<quint16>(qurl.port(0));
    ep.path = qurl.path();
    if (ep.host.isEmpty())
        return ep;
    if (ok) *ok = true;
    return ep;
}

TcpAdapter::TcpAdapter(QObject *parent)
    : IProtocolAdapter(parent)
{
}

TcpAdapter::~TcpAdapter()
{
    close();
}

bool TcpAdapter::open(const QString &host, quint16 port, bool serverMode)
{
    close();
    m_host = host;
    m_port = port;
    m_serverMode = serverMode;
    if (serverMode) {
        if (!m_server) m_server = new QTcpServer(this);
        const bool listening = m_server->listen(QHostAddress(host.isEmpty() ? QStringLiteral("0.0.0.0") : host), port);
        if (listening)
            connect(m_server, &QTcpServer::newConnection, this, &TcpAdapter::onNewConnection);
        emit openChanged(listening);
        return listening;
    }
    if (!m_socket) {
        m_socket = new QTcpSocket(this);
        connect(m_socket, &QTcpSocket::readyRead, this, &TcpAdapter::onReadyRead);
        connect(m_socket, &QTcpSocket::disconnected, this, &TcpAdapter::onDisconnected);
    }
    m_socket->connectToHost(host, port);
    emit openChanged(true); // 异步连接：以 openChanged/state 为准
    return true;
}

void TcpAdapter::close()
{
    if (m_socket) { m_socket->abort(); m_socket->deleteLater(); m_socket = nullptr; }
    for (QTcpSocket *client : m_clients)
        client->deleteLater();
    m_clients.clear();
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    emit openChanged(false);
}

bool TcpAdapter::isOpen() const
{
    if (m_serverMode)
        return m_server && m_server->isListening();
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

bool TcpAdapter::send(const QByteArray &data)
{
    if (data.isEmpty())
        return false;
    if (m_serverMode) {
        bool any = false;
        for (QTcpSocket *client : m_clients) {
            if (client->state() == QAbstractSocket::ConnectedState) {
                client->write(data);
                any = true;
            }
        }
        return any;
    }
    if (!isOpen())
        return false;
    return m_socket->write(data) == data.size();
}

void TcpAdapter::onReadyRead()
{
    if (auto *socket = qobject_cast<QTcpSocket *>(sender()))
        emit bytesReceived(socket->readAll());
}

void TcpAdapter::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *client = m_server->nextPendingConnection();
        m_clients.append(client);
        connect(client, &QTcpSocket::readyRead, this, &TcpAdapter::onReadyRead);
        connect(client, &QTcpSocket::disconnected, this, &TcpAdapter::onDisconnected);
    }
}

void TcpAdapter::onDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    m_clients.removeAll(socket);
}

UdpAdapter::UdpAdapter(QObject *parent)
    : IProtocolAdapter(parent)
{
    connect(&m_socket, &QUdpSocket::readyRead, this, &UdpAdapter::onReadyRead);
}

bool UdpAdapter::open(const QString &host, quint16 port, bool serverMode)
{
    m_host = host;
    m_port = port;
    m_open = serverMode ? m_socket.bind(QHostAddress(host.isEmpty() ? QStringLiteral("0.0.0.0") : host), port)
                        : true;
    emit openChanged(m_open);
    return m_open;
}

void UdpAdapter::close()
{
    if (m_open)
        m_socket.close();
    m_open = false;
    emit openChanged(false);
}

bool UdpAdapter::send(const QByteArray &data)
{
    if (data.isEmpty() || m_host.isEmpty() || m_port == 0)
        return false;
    return m_socket.writeDatagram(data, QHostAddress(m_host), m_port) == data.size();
}

void UdpAdapter::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(static_cast<int>(m_socket.pendingDatagramSize()));
        m_socket.readDatagram(data.data(), data.size());
        emit bytesReceived(data);
    }
}

WsAdapter::WsAdapter(QObject *parent)
    : IProtocolAdapter(parent)
{
}

WsAdapter::~WsAdapter()
{
    close();
}

bool WsAdapter::open(const QString &host, quint16 port, bool serverMode)
{
    close();
    m_host = host;
    m_port = port;
    m_serverMode = serverMode;
    if (serverMode) {
        if (!m_server) {
            m_server = new QWebSocketServer(QStringLiteral("LightShow"), QWebSocketServer::NonSecureMode, this);
            connect(m_server, &QWebSocketServer::newConnection, this, &WsAdapter::onNewConnection);
        }
        const bool ok = m_server->listen(QHostAddress(host.isEmpty() ? QStringLiteral("0.0.0.0") : host), port);
        emit openChanged(ok);
        return ok;
    }
    if (!m_socket) {
        m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
        connect(m_socket, &QWebSocket::connected, this, &WsAdapter::onConnected);
        connect(m_socket, &QWebSocket::disconnected, this, &WsAdapter::onDisconnected);
        connect(m_socket, &QWebSocket::textMessageReceived, this, &WsAdapter::onTextMessage);
        connect(m_socket, &QWebSocket::binaryMessageReceived, this, &WsAdapter::onBinaryMessage);
    }
    m_socket->open(QUrl(QStringLiteral("ws://%1:%2").arg(host).arg(port)));
    return true;
}

void WsAdapter::close()
{
    if (m_socket) { m_socket->close(); m_socket->deleteLater(); m_socket = nullptr; }
    for (QWebSocket *client : m_clients)
        client->deleteLater();
    m_clients.clear();
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    emit openChanged(false);
}

bool WsAdapter::isOpen() const
{
    if (m_serverMode)
        return m_server && m_server->isListening();
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

bool WsAdapter::send(const QByteArray &data)
{
    if (data.isEmpty())
        return false;
    if (m_serverMode) {
        bool any = false;
        for (QWebSocket *client : m_clients) {
            client->sendBinaryMessage(data);
            any = true;
        }
        return any;
    }
    if (!isOpen()) return false;
    m_socket->sendBinaryMessage(data);
    return true;
}

void WsAdapter::onConnected() { emit openChanged(true); }

void WsAdapter::onDisconnected() { emit openChanged(false); }

void WsAdapter::onTextMessage(const QString &message) { emit bytesReceived(message.toUtf8()); }

void WsAdapter::onBinaryMessage(const QByteArray &message) { emit bytesReceived(message); }

void WsAdapter::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QWebSocket *client = m_server->nextPendingConnection();
        m_clients.append(client);
        connect(client, &QWebSocket::binaryMessageReceived, this, &WsAdapter::onBinaryMessage);
        connect(client, &QWebSocket::textMessageReceived, this, &WsAdapter::onTextMessage);
        connect(client, &QWebSocket::disconnected, this, &WsAdapter::onDisconnected);
    }
}

#ifdef LS_HAS_MQTT
MqttAdapter::MqttAdapter(QObject *parent)
    : IProtocolAdapter(parent)
{
    connect(&m_client, &QMqttClient::connected, this, &MqttAdapter::onConnected);
    connect(&m_client, &QMqttClient::messageReceived, this, &MqttAdapter::onMessageReceived);
}

void MqttAdapter::setCredentials(const QString &username, const QString &password)
{
    m_client.setUsername(username);
    m_client.setPassword(password);
}

bool MqttAdapter::open(const QString &host, quint16 port, bool serverMode)
{
    Q_UNUSED(serverMode)
    m_client.setHostname(host);
    m_client.setPort(port);
    m_client.connectToHost();
    return true;
}

void MqttAdapter::close()
{
    m_client.disconnectFromHost();
    emit openChanged(false);
}

bool MqttAdapter::isOpen() const
{
    return m_client.state() == QMqttClient::Connected;
}

bool MqttAdapter::send(const QByteArray &data)
{
    if (!isOpen()) return false;
    const auto topic = QMqttTopicName(m_topic + QStringLiteral("/down"));
    return m_client.publish(topic, data) >= 0;
}

void MqttAdapter::onConnected()
{
    m_client.subscribe(QMqttTopicFilter(m_topic + QStringLiteral("/up")));
    emit openChanged(true);
}

void MqttAdapter::onMessageReceived(const QByteArray &message, const QMqttTopicName &topic)
{
    Q_UNUSED(topic)
    emit bytesReceived(message);
}
#endif

} // namespace ls
