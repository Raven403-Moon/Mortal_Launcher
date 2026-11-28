// SPDX-License-Identifier: GPL-3.0-only

#include "SessionProxyManager.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QtConcurrentMap>
#include <algorithm>
#include <utility>

namespace {

bool isValidPortNumber(int value, quint16& outPort)
{
    if (value <= 0 || value > 65535) {
        return false;
    }
    outPort = static_cast<quint16>(value);
    return true;
}

bool hasUnsupportedChars(const QString& text)
{
    for (const QChar ch : text) {
        if (ch.isSpace() || ch.unicode() < 0x20 || ch == '"' || ch == '\'' || ch == ';' || ch == '&' || ch == '|' || ch == '`' ||
            ch == '$' || ch == '\\') {
            return true;
        }
    }
    return false;
}

bool readExactBytes(QTcpSocket& sock, int count, int deadlineMs, QElapsedTimer& timer, QByteArray& out)
{
    out.clear();
    while (out.size() < count) {
        const int remaining = deadlineMs - static_cast<int>(timer.elapsed());
        if (remaining <= 0) {
            return false;
        }
        if (sock.bytesAvailable() <= 0 && !sock.waitForReadyRead(remaining)) {
            return false;
        }
        out.append(sock.read(count - out.size()));
    }
    return true;
}

bool readHttpHeaderBlock(QTcpSocket& sock, int deadlineMs, QElapsedTimer& timer, QByteArray& out, QByteArray& leftover)
{
    out.clear();
    leftover.clear();
    while (out.size() < 16384) {
        const int idx = out.indexOf("\r\n\r\n");
        if (idx >= 0) {
            leftover = out.mid(idx + 4);
            out.truncate(idx + 4);
            return true;
        }
        const int remaining = deadlineMs - static_cast<int>(timer.elapsed());
        if (remaining <= 0) {
            return false;
        }
        if (sock.bytesAvailable() <= 0 && !sock.waitForReadyRead(remaining)) {
            return false;
        }
        out.append(sock.readAll());
    }
    return false;
}

int parseHttpStatusCode(const QByteArray& headerBlock)
{
    const int lineEnd = headerBlock.indexOf("\r\n");
    const QByteArray firstLine = (lineEnd >= 0) ? headerBlock.left(lineEnd) : headerBlock;
    const QList<QByteArray> parts = firstLine.split(' ');
    if (parts.size() < 2 || !parts[0].startsWith("HTTP/")) {
        return -1;
    }
    bool ok = false;
    const int code = parts[1].toInt(&ok);
    return ok ? code : -1;
}

QByteArray buildHttpConnectRequest(const QString& targetHost, quint16 targetPort, const CustomProxySpec& upstream)
{
    const QString formattedHost = targetHost.contains(':') ? QString("[%1]").arg(targetHost) : targetHost;
    const QString authority = QString("%1:%2").arg(formattedHost).arg(targetPort);
    QByteArray req = "CONNECT " + authority.toUtf8() + " HTTP/1.1\r\n";
    req += "Host: " + authority.toUtf8() + "\r\n";
    req += "Proxy-Connection: Keep-Alive\r\n";
    if (upstream.hasAuth()) {
        const QByteArray creds = (upstream.username + QStringLiteral(":") + upstream.password).toUtf8().toBase64();
        req += "Proxy-Authorization: Basic " + creds + "\r\n";
    }
    req += "\r\n";
    return req;
}

QByteArray buildSocks5ConnectRequest(const QString& host, quint16 port)
{
    QByteArray req;
    const QHostAddress ip(host);
    if (!ip.isNull()) {
        if (ip.protocol() == QAbstractSocket::IPv4Protocol) {
            const quint32 v4 = ip.toIPv4Address();
            req.append(char(0x05));
            req.append(char(0x01));
            req.append(char(0x00));
            req.append(char(0x01));
            req.append(char((v4 >> 24) & 0xFF));
            req.append(char((v4 >> 16) & 0xFF));
            req.append(char((v4 >> 8) & 0xFF));
            req.append(char(v4 & 0xFF));
        } else {
            const Q_IPV6ADDR v6 = ip.toIPv6Address();
            req.append(char(0x05));
            req.append(char(0x01));
            req.append(char(0x00));
            req.append(char(0x04));
            req.append(reinterpret_cast<const char*>(v6.c), 16);
        }
    } else {
        const QByteArray domain = host.toUtf8();
        if (domain.isEmpty() || domain.size() > 255) {
            return {};
        }
        req.append(char(0x05));
        req.append(char(0x01));
        req.append(char(0x00));
        req.append(char(0x03));
        req.append(char(domain.size()));
        req.append(domain);
    }
    req.append(char((port >> 8) & 0xFF));
    req.append(char(port & 0xFF));
    return req;
}

bool decodeSocks5TargetFromRequest(const QByteArray& req, QString& outHost, quint16& outPort)
{
    if (req.size() < 7 || static_cast<unsigned char>(req[0]) != 0x05) {
        return false;
    }
    const unsigned char atyp = static_cast<unsigned char>(req[3]);
    int portOffset = -1;
    if (atyp == 0x01 && req.size() >= 10) {
        const quint32 ipv4 = (static_cast<quint32>(static_cast<unsigned char>(req[4])) << 24) |
                             (static_cast<quint32>(static_cast<unsigned char>(req[5])) << 16) |
                             (static_cast<quint32>(static_cast<unsigned char>(req[6])) << 8) |
                             static_cast<quint32>(static_cast<unsigned char>(req[7]));
        outHost = QHostAddress(ipv4).toString();
        portOffset = 8;
    } else if (atyp == 0x04 && req.size() >= 22) {
        Q_IPV6ADDR v6;
        memcpy(v6.c, req.constData() + 4, 16);
        outHost = QHostAddress(v6).toString();
        portOffset = 20;
    } else if (atyp == 0x03 && req.size() >= 7) {
        const int len = static_cast<unsigned char>(req[4]);
        if (req.size() < 5 + len + 2) {
            return false;
        }
        outHost = QString::fromUtf8(req.mid(5, len));
        portOffset = 5 + len;
    } else {
        return false;
    }
    outPort = static_cast<quint16>((static_cast<unsigned char>(req[portOffset]) << 8) |
                                   static_cast<unsigned char>(req[portOffset + 1]));
    return !outHost.isEmpty() && outPort > 0;
}

bool probeHttpProxy(const CustomProxySpec& proxy, const QString& targetHost, quint16 targetPort, int timeoutMs, int& outMs, QString& outErr)
{
    QTcpSocket sock;
    QElapsedTimer timer;
    timer.start();

    sock.connectToHost(proxy.host, proxy.port);
    if (!sock.waitForConnected(timeoutMs)) {
        outErr = sock.errorString();
        return false;
    }

    const QString probeHost = (!targetHost.trimmed().isEmpty() && !SessionProxyManager::isLocalTargetHost(targetHost))
                                  ? targetHost.trimmed()
                                  : QStringLiteral("sessionserver.mojang.com");
    const quint16 probePort = (!targetHost.trimmed().isEmpty() && !SessionProxyManager::isLocalTargetHost(targetHost))
                                  ? targetPort
                                  : 443;

    const QByteArray req = buildHttpConnectRequest(probeHost, probePort, proxy);
    if (sock.write(req) != req.size() || !sock.waitForBytesWritten(timeoutMs)) {
        outErr = QStringLiteral("Failed to write HTTP CONNECT request");
        return false;
    }

    QByteArray header;
    QByteArray leftover;
    if (!readHttpHeaderBlock(sock, timeoutMs, timer, header, leftover)) {
        outErr = QStringLiteral("Timed out waiting for HTTP CONNECT reply");
        return false;
    }
    const int status = parseHttpStatusCode(header);
    if (status < 200 || status >= 300) {
        outErr = QString("HTTP proxy returned status %1").arg(status);
        return false;
    }

    outMs = qMax(1, static_cast<int>(timer.elapsed()));
    return true;
}

bool probeSocks5Proxy(const CustomProxySpec& proxy,
                      const QString& targetHost,
                      quint16 targetPort,
                      int timeoutMs,
                      int& outMs,
                      QString& outErr,
                      bool& outLooksHttp)
{
    outLooksHttp = false;
    QTcpSocket sock;
    QElapsedTimer timer;
    timer.start();

    sock.connectToHost(proxy.host, proxy.port);
    if (!sock.waitForConnected(timeoutMs)) {
        outErr = sock.errorString();
        return false;
    }

    const bool useAuth = proxy.hasAuth();
    QByteArray greeting;
    greeting.append(char(0x05));
    greeting.append(char(0x01));
    greeting.append(char(useAuth ? 0x02 : 0x00));
    if (sock.write(greeting) != greeting.size() || !sock.waitForBytesWritten(timeoutMs)) {
        outErr = QStringLiteral("Failed to write SOCKS5 greeting");
        return false;
    }

    QByteArray reply;
    if (!readExactBytes(sock, 2, timeoutMs, timer, reply)) {
        outLooksHttp = true;
        outErr = QStringLiteral("No SOCKS5 greeting reply");
        return false;
    }
    if (static_cast<unsigned char>(reply[0]) != 0x05) {
        outLooksHttp = true;
        outErr = QStringLiteral("Non-SOCKS5 greeting reply");
        return false;
    }

    const unsigned char chosenMethod = static_cast<unsigned char>(reply[1]);
    if (chosenMethod == 0xFF) {
        outErr = QStringLiteral("SOCKS5 proxy rejected authentication methods");
        return false;
    }
    if (chosenMethod == 0x02) {
        const QByteArray u = proxy.username.toUtf8();
        const QByteArray p = proxy.password.toUtf8();
        if (u.size() > 255 || p.size() > 255) {
            outErr = QStringLiteral("SOCKS5 username/password exceeds 255 bytes");
            return false;
        }
        QByteArray authReq;
        authReq.append(char(0x01));
        authReq.append(char(u.size()));
        authReq.append(u);
        authReq.append(char(p.size()));
        authReq.append(p);
        if (sock.write(authReq) != authReq.size() || !sock.waitForBytesWritten(timeoutMs)) {
            outErr = QStringLiteral("Failed to send SOCKS5 credentials");
            return false;
        }
        if (!readExactBytes(sock, 2, timeoutMs, timer, reply) || reply[1] != 0x00) {
            outErr = QStringLiteral("SOCKS5 authentication failed");
            return false;
        }
    } else if (chosenMethod != 0x00) {
        outErr = QStringLiteral("Unsupported SOCKS5 auth method");
        return false;
    }

    if (!targetHost.trimmed().isEmpty() && targetPort > 0 && !SessionProxyManager::isLocalTargetHost(targetHost)) {
        const QByteArray connReq = buildSocks5ConnectRequest(targetHost.trimmed(), targetPort);
        if (connReq.isEmpty() || sock.write(connReq) != connReq.size() || !sock.waitForBytesWritten(timeoutMs)) {
            outErr = QStringLiteral("Failed to send SOCKS5 CONNECT request");
            return false;
        }
        if (!readExactBytes(sock, 4, timeoutMs, timer, reply) || reply[0] != 0x05 || reply[1] != 0x00) {
            outErr = QStringLiteral("Target blocked or unreachable via proxy");
            return false;
        }
        const unsigned char atyp = static_cast<unsigned char>(reply[3]);
        int extraBytes = 2;
        if (atyp == 0x01) {
            extraBytes += 4;
        } else if (atyp == 0x04) {
            extraBytes += 16;
        } else if (atyp == 0x03) {
            QByteArray lenByte;
            if (!readExactBytes(sock, 1, timeoutMs, timer, lenByte)) {
                outErr = QStringLiteral("Truncated SOCKS5 CONNECT reply");
                return false;
            }
            extraBytes += static_cast<unsigned char>(lenByte[0]);
        }
        QByteArray discard;
        if (!readExactBytes(sock, extraBytes, timeoutMs, timer, discard)) {
            outErr = QStringLiteral("Truncated SOCKS5 CONNECT address");
            return false;
        }
    }

    outMs = qMax(1, static_cast<int>(timer.elapsed()));
    return true;
}

ProxyProbeResult probeSingleProxy(const CustomProxySpec& proxy, const QString& targetHost, quint16 targetPort, int timeoutMs)
{
    ProxyProbeResult res;
    res.proxy = proxy;
    if (!proxy.isValid()) {
        res.error = QStringLiteral("Invalid proxy entry");
        return res;
    }

    if (proxy.protocol == ProxyProtocol::Http) {
        int ms = -1;
        QString err;
        if (probeHttpProxy(proxy, targetHost, targetPort, timeoutMs, ms, err)) {
            res.reachable = true;
            res.latencyMs = ms;
        } else {
            res.error = err;
        }
        return res;
    }

    int socksMs = -1;
    QString socksErr;
    bool looksHttp = false;
    if (probeSocks5Proxy(proxy, targetHost, targetPort, timeoutMs, socksMs, socksErr, looksHttp)) {
        res.reachable = true;
        res.latencyMs = socksMs;
        if (res.proxy.protocol == ProxyProtocol::Auto) {
            res.proxy.protocol = ProxyProtocol::Socks5;
        }
        return res;
    }

    if (proxy.protocol == ProxyProtocol::Auto && looksHttp) {
        int httpMs = -1;
        QString httpErr;
        if (probeHttpProxy(proxy, targetHost, targetPort, timeoutMs, httpMs, httpErr)) {
            res.reachable = true;
            res.latencyMs = httpMs;
            res.proxy.protocol = ProxyProtocol::Http;
            return res;
        }
        res.error = httpErr;
        return res;
    }

    res.error = socksErr;
    return res;
}

class Socks5RelayConnection : public QObject {
    Q_OBJECT

   public:
    Socks5RelayConnection(QTcpSocket* client, const CustomProxySpec& upstream, QObject* parent = nullptr)
        : QObject(parent), m_client(client), m_upstream(upstream)
    {
        m_client->setParent(this);
        connect(m_client, &QTcpSocket::readyRead, this, &Socks5RelayConnection::onClientReadyRead);
        connect(m_client, &QTcpSocket::disconnected, this, &Socks5RelayConnection::closeBoth);
        connect(m_client, &QTcpSocket::errorOccurred, this, &Socks5RelayConnection::closeBoth);
    }

   private slots:
    void onClientReadyRead()
    {
        if (m_closed) {
            return;
        }
        if (m_state == State::Relaying) {
            if (m_remote && m_remote->state() == QAbstractSocket::ConnectedState) {
                m_remote->write(m_client->readAll());
            }
            return;
        }

        m_clientBuf.append(m_client->readAll());
        if (m_state == State::WaitClientGreeting) {
            if (m_clientBuf.size() < 2) {
                return;
            }
            if (static_cast<unsigned char>(m_clientBuf[0]) != 0x05) {
                closeBoth();
                return;
            }
            const int nMethods = static_cast<unsigned char>(m_clientBuf[1]);
            if (m_clientBuf.size() < 2 + nMethods) {
                return;
            }
            m_clientBuf.remove(0, 2 + nMethods);
            const char resp[2] = { 0x05, 0x00 };
            m_client->write(resp, 2);
            m_state = State::WaitClientRequest;
        }

        if (m_state == State::WaitClientRequest) {
            if (m_clientBuf.size() < 4) {
                return;
            }
            if (static_cast<unsigned char>(m_clientBuf[0]) != 0x05) {
                closeBoth();
                return;
            }
            const unsigned char atyp = static_cast<unsigned char>(m_clientBuf[3]);
            int reqLen = -1;
            if (atyp == 0x01) {
                reqLen = 4 + 4 + 2;
            } else if (atyp == 0x04) {
                reqLen = 4 + 16 + 2;
            } else if (atyp == 0x03) {
                if (m_clientBuf.size() < 5) {
                    return;
                }
                reqLen = 4 + 1 + static_cast<unsigned char>(m_clientBuf[4]) + 2;
            } else {
                closeBoth();
                return;
            }
            if (m_clientBuf.size() < reqLen) {
                return;
            }
            m_pendingRequest = m_clientBuf.left(reqLen);
            m_clientBuf.remove(0, reqLen);
            startUpstream(m_upstream.protocol == ProxyProtocol::Http);
        }
    }

    void onRemoteConnected()
    {
        if (m_closed || !m_remote) {
            return;
        }
        if (m_usingHttpUpstream) {
            QString targetHost;
            quint16 targetPort = 0;
            if (!decodeSocks5TargetFromRequest(m_pendingRequest, targetHost, targetPort)) {
                sendFailureAndClose();
                return;
            }
            m_state = State::WaitUpstreamHttpConnect;
            m_remote->write(buildHttpConnectRequest(targetHost, targetPort, m_upstream));
            return;
        }

        m_state = State::WaitUpstreamGreeting;
        const bool useAuth = m_upstream.hasAuth();
        QByteArray greeting;
        greeting.append(char(0x05));
        greeting.append(char(0x01));
        greeting.append(char(useAuth ? 0x02 : 0x00));
        m_remote->write(greeting);
    }

    void onRemoteReadyRead()
    {
        if (m_closed || !m_remote) {
            return;
        }
        if (m_state == State::Relaying) {
            if (m_client && m_client->state() == QAbstractSocket::ConnectedState) {
                m_client->write(m_remote->readAll());
            }
            return;
        }

        m_remoteBuf.append(m_remote->readAll());

        if (m_state == State::WaitUpstreamHttpConnect) {
            const int headerEnd = m_remoteBuf.indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const QByteArray header = m_remoteBuf.left(headerEnd + 4);
            m_remoteBuf.remove(0, headerEnd + 4);
            const int status = parseHttpStatusCode(header);
            if (status < 200 || status >= 300) {
                sendFailureAndClose();
                return;
            }
            const char okReply[10] = { 0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0 };
            m_client->write(okReply, sizeof(okReply));
            m_state = State::Relaying;
            if (!m_remoteBuf.isEmpty()) {
                m_client->write(m_remoteBuf);
                m_remoteBuf.clear();
            }
            if (!m_clientBuf.isEmpty()) {
                m_remote->write(m_clientBuf);
                m_clientBuf.clear();
            }
            return;
        }

        if (m_state == State::WaitUpstreamGreeting) {
            if (m_remoteBuf.size() < 2) {
                return;
            }
            if (static_cast<unsigned char>(m_remoteBuf[0]) != 0x05) {
                if (m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                    m_triedHttpFallback = true;
                    startUpstream(true);
                    return;
                }
                sendFailureAndClose();
                return;
            }
            const unsigned char method = static_cast<unsigned char>(m_remoteBuf[1]);
            m_remoteBuf.remove(0, 2);
            if (method == 0x00) {
                m_state = State::WaitUpstreamConnectReply;
                m_remote->write(m_pendingRequest);
            } else if (method == 0x02) {
                const QByteArray u = m_upstream.username.toUtf8();
                const QByteArray p = m_upstream.password.toUtf8();
                if (u.size() > 255 || p.size() > 255) {
                    sendFailureAndClose();
                    return;
                }
                QByteArray authReq;
                authReq.append(char(0x01));
                authReq.append(char(u.size()));
                authReq.append(u);
                authReq.append(char(p.size()));
                authReq.append(p);
                m_state = State::WaitUpstreamAuth;
                m_remote->write(authReq);
            } else {
                sendFailureAndClose();
                return;
            }
        }

        if (m_state == State::WaitUpstreamAuth) {
            if (m_remoteBuf.size() < 2) {
                return;
            }
            const bool authOk = (m_remoteBuf[1] == 0x00);
            m_remoteBuf.remove(0, 2);
            if (!authOk) {
                sendFailureAndClose();
                return;
            }
            m_state = State::WaitUpstreamConnectReply;
            m_remote->write(m_pendingRequest);
        }

        if (m_state == State::WaitUpstreamConnectReply) {
            if (m_remoteBuf.size() < 4) {
                return;
            }
            const unsigned char atyp = static_cast<unsigned char>(m_remoteBuf[3]);
            int repLen = -1;
            if (atyp == 0x01) {
                repLen = 4 + 4 + 2;
            } else if (atyp == 0x04) {
                repLen = 4 + 16 + 2;
            } else if (atyp == 0x03) {
                if (m_remoteBuf.size() < 5) {
                    return;
                }
                repLen = 4 + 1 + static_cast<unsigned char>(m_remoteBuf[4]) + 2;
            } else {
                sendFailureAndClose();
                return;
            }
            if (m_remoteBuf.size() < repLen) {
                return;
            }
            const QByteArray connectReply = m_remoteBuf.left(repLen);
            m_remoteBuf.remove(0, repLen);
            m_client->write(connectReply);
            if (connectReply[1] != 0x00) {
                closeBoth();
                return;
            }
            m_state = State::Relaying;
            if (!m_remoteBuf.isEmpty()) {
                m_client->write(m_remoteBuf);
                m_remoteBuf.clear();
            }
            if (!m_clientBuf.isEmpty()) {
                m_remote->write(m_clientBuf);
                m_clientBuf.clear();
            }
        }
    }

    void closeBoth()
    {
        if (m_closed) {
            return;
        }
        m_closed = true;
        if (m_client) {
            m_client->disconnect(this);
            m_client->close();
        }
        if (m_remote) {
            m_remote->disconnect(this);
            m_remote->close();
        }
        deleteLater();
    }

   private:
    enum class State {
        WaitClientGreeting,
        WaitClientRequest,
        ConnectingUpstream,
        WaitUpstreamGreeting,
        WaitUpstreamAuth,
        WaitUpstreamConnectReply,
        WaitUpstreamHttpConnect,
        Relaying
    };

    void startUpstream(bool useHttp)
    {
        if (m_remote) {
            m_remote->disconnect(this);
            m_remote->close();
            m_remote->deleteLater();
            m_remote = nullptr;
        }
        m_remoteBuf.clear();
        m_usingHttpUpstream = useHttp;
        m_state = State::ConnectingUpstream;
        m_remote = new QTcpSocket(this);
        connect(m_remote, &QTcpSocket::connected, this, &Socks5RelayConnection::onRemoteConnected);
        connect(m_remote, &QTcpSocket::readyRead, this, &Socks5RelayConnection::onRemoteReadyRead);
        connect(m_remote, &QTcpSocket::disconnected, this, [this]() {
            if (m_state == State::WaitUpstreamGreeting && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                m_triedHttpFallback = true;
                startUpstream(true);
                return;
            }
            closeBoth();
        });
        connect(m_remote, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError err) {
            if (err == QAbstractSocket::RemoteHostClosedError && m_state == State::WaitUpstreamGreeting
                && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                m_triedHttpFallback = true;
                startUpstream(true);
                return;
            }
            if (m_state != State::Relaying) {
                sendFailureAndClose();
            } else {
                closeBoth();
            }
        });
        if (!useHttp && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
            QTimer::singleShot(350, m_remote, [this]() {
                if (!m_closed && m_state == State::WaitUpstreamGreeting && !m_triedHttpFallback) {
                    m_triedHttpFallback = true;
                    startUpstream(true);
                }
            });
        }
        m_remote->connectToHost(m_upstream.host, m_upstream.port);
    }

    void sendFailureAndClose()
    {
        if (!m_closed && m_client && m_client->state() == QAbstractSocket::ConnectedState) {
            const char failReply[10] = { 0x05, 0x01, 0x00, 0x01, 0, 0, 0, 0, 0, 0 };
            m_client->write(failReply, sizeof(failReply));
            m_client->flush();
        }
        closeBoth();
    }

    QTcpSocket* m_client = nullptr;
    QTcpSocket* m_remote = nullptr;
    CustomProxySpec m_upstream;
    State m_state = State::WaitClientGreeting;
    QByteArray m_clientBuf;
    QByteArray m_remoteBuf;
    QByteArray m_pendingRequest;
    bool m_usingHttpUpstream = false;
    bool m_triedHttpFallback = false;
    bool m_closed = false;
};

class GameTunnelConnection : public QObject {
    Q_OBJECT

   public:
    GameTunnelConnection(QTcpSocket* client, const CustomProxySpec& upstream, QString targetHost, quint16 targetPort, QObject* parent = nullptr)
        : QObject(parent), m_client(client), m_upstream(upstream), m_targetHost(std::move(targetHost)), m_targetPort(targetPort)
    {
        m_client->setParent(this);
        connect(m_client, &QTcpSocket::readyRead, this, &GameTunnelConnection::onClientReadyRead);
        connect(m_client, &QTcpSocket::disconnected, this, &GameTunnelConnection::closeBoth);
        connect(m_client, &QTcpSocket::errorOccurred, this, &GameTunnelConnection::closeBoth);
        startUpstream(m_upstream.protocol == ProxyProtocol::Http);
    }

   private slots:
    void onClientReadyRead()
    {
        if (m_closed) {
            return;
        }
        if (m_state == State::Relaying) {
            if (m_remote && m_remote->state() == QAbstractSocket::ConnectedState) {
                m_remote->write(m_client->readAll());
            }
            return;
        }
        m_clientBuf.append(m_client->readAll());
    }

    void onRemoteConnected()
    {
        if (m_closed || !m_remote) {
            return;
        }
        if (m_usingHttpUpstream) {
            m_state = State::WaitHttpConnect;
            m_remote->write(buildHttpConnectRequest(m_targetHost, m_targetPort, m_upstream));
            return;
        }
        m_state = State::WaitSocksGreeting;
        const bool useAuth = m_upstream.hasAuth();
        QByteArray greeting;
        greeting.append(char(0x05));
        greeting.append(char(0x01));
        greeting.append(char(useAuth ? 0x02 : 0x00));
        m_remote->write(greeting);
    }

    void onRemoteReadyRead()
    {
        if (m_closed || !m_remote) {
            return;
        }
        if (m_state == State::Relaying) {
            if (m_client && m_client->state() == QAbstractSocket::ConnectedState) {
                m_client->write(m_remote->readAll());
            }
            return;
        }

        m_remoteBuf.append(m_remote->readAll());
        if (m_state == State::WaitHttpConnect) {
            const int headerEnd = m_remoteBuf.indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const QByteArray header = m_remoteBuf.left(headerEnd + 4);
            m_remoteBuf.remove(0, headerEnd + 4);
            const int status = parseHttpStatusCode(header);
            if (status < 200 || status >= 300) {
                closeBoth();
                return;
            }
            enterRelaying();
            return;
        }

        if (m_state == State::WaitSocksGreeting) {
            if (m_remoteBuf.size() < 2) {
                return;
            }
            if (static_cast<unsigned char>(m_remoteBuf[0]) != 0x05) {
                if (m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                    m_triedHttpFallback = true;
                    startUpstream(true);
                    return;
                }
                closeBoth();
                return;
            }
            const unsigned char method = static_cast<unsigned char>(m_remoteBuf[1]);
            m_remoteBuf.remove(0, 2);
            if (method == 0x00) {
                m_state = State::WaitSocksConnect;
                m_remote->write(buildSocks5ConnectRequest(m_targetHost, m_targetPort));
            } else if (method == 0x02) {
                const QByteArray u = m_upstream.username.toUtf8();
                const QByteArray p = m_upstream.password.toUtf8();
                if (u.size() > 255 || p.size() > 255) {
                    closeBoth();
                    return;
                }
                QByteArray authReq;
                authReq.append(char(0x01));
                authReq.append(char(u.size()));
                authReq.append(u);
                authReq.append(char(p.size()));
                authReq.append(p);
                m_state = State::WaitSocksAuth;
                m_remote->write(authReq);
            } else {
                closeBoth();
                return;
            }
        }

        if (m_state == State::WaitSocksAuth) {
            if (m_remoteBuf.size() < 2) {
                return;
            }
            const bool authOk = (m_remoteBuf[1] == 0x00);
            m_remoteBuf.remove(0, 2);
            if (!authOk) {
                closeBoth();
                return;
            }
            m_state = State::WaitSocksConnect;
            m_remote->write(buildSocks5ConnectRequest(m_targetHost, m_targetPort));
        }

        if (m_state == State::WaitSocksConnect) {
            if (m_remoteBuf.size() < 4) {
                return;
            }
            const unsigned char atyp = static_cast<unsigned char>(m_remoteBuf[3]);
            int repLen = -1;
            if (atyp == 0x01) {
                repLen = 4 + 4 + 2;
            } else if (atyp == 0x04) {
                repLen = 4 + 16 + 2;
            } else if (atyp == 0x03) {
                if (m_remoteBuf.size() < 5) {
                    return;
                }
                repLen = 4 + 1 + static_cast<unsigned char>(m_remoteBuf[4]) + 2;
            } else {
                closeBoth();
                return;
            }
            if (m_remoteBuf.size() < repLen) {
                return;
            }
            const QByteArray connectReply = m_remoteBuf.left(repLen);
            m_remoteBuf.remove(0, repLen);
            if (connectReply[1] != 0x00) {
                closeBoth();
                return;
            }
            enterRelaying();
        }
    }

    void closeBoth()
    {
        if (m_closed) {
            return;
        }
        m_closed = true;
        if (m_client) {
            m_client->disconnect(this);
            m_client->close();
        }
        if (m_remote) {
            m_remote->disconnect(this);
            m_remote->close();
        }
        deleteLater();
    }

   private:
    enum class State { ConnectingUpstream, WaitSocksGreeting, WaitSocksAuth, WaitSocksConnect, WaitHttpConnect, Relaying };

    void enterRelaying()
    {
        m_state = State::Relaying;
        if (!m_remoteBuf.isEmpty() && m_client && m_client->state() == QAbstractSocket::ConnectedState) {
            m_client->write(m_remoteBuf);
            m_remoteBuf.clear();
        }
        if (!m_clientBuf.isEmpty() && m_remote && m_remote->state() == QAbstractSocket::ConnectedState) {
            m_remote->write(m_clientBuf);
            m_clientBuf.clear();
        }
    }

    void startUpstream(bool useHttp)
    {
        if (m_remote) {
            m_remote->disconnect(this);
            m_remote->close();
            m_remote->deleteLater();
            m_remote = nullptr;
        }
        m_remoteBuf.clear();
        m_usingHttpUpstream = useHttp;
        m_state = State::ConnectingUpstream;
        m_remote = new QTcpSocket(this);
        connect(m_remote, &QTcpSocket::connected, this, &GameTunnelConnection::onRemoteConnected);
        connect(m_remote, &QTcpSocket::readyRead, this, &GameTunnelConnection::onRemoteReadyRead);
        connect(m_remote, &QTcpSocket::disconnected, this, [this]() {
            if (m_state == State::WaitSocksGreeting && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                m_triedHttpFallback = true;
                startUpstream(true);
                return;
            }
            closeBoth();
        });
        connect(m_remote, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError err) {
            if (err == QAbstractSocket::RemoteHostClosedError && m_state == State::WaitSocksGreeting
                && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
                m_triedHttpFallback = true;
                startUpstream(true);
                return;
            }
            closeBoth();
        });
        if (!useHttp && m_upstream.protocol == ProxyProtocol::Auto && !m_triedHttpFallback) {
            QTimer::singleShot(350, m_remote, [this]() {
                if (!m_closed && m_state == State::WaitSocksGreeting && !m_triedHttpFallback) {
                    m_triedHttpFallback = true;
                    startUpstream(true);
                }
            });
        }
        m_remote->connectToHost(m_upstream.host, m_upstream.port);
    }

    QTcpSocket* m_client = nullptr;
    QTcpSocket* m_remote = nullptr;
    CustomProxySpec m_upstream;
    QString m_targetHost;
    quint16 m_targetPort = 25565;
    State m_state = State::ConnectingUpstream;
    QByteArray m_clientBuf;
    QByteArray m_remoteBuf;
    bool m_usingHttpUpstream = false;
    bool m_triedHttpFallback = false;
    bool m_closed = false;
};

}  // namespace

QString CustomProxySpec::protocolName() const
{
    switch (protocol) {
        case ProxyProtocol::Http:
            return QStringLiteral("http");
        case ProxyProtocol::Socks5:
            return QStringLiteral("socks5");
        case ProxyProtocol::Auto:
        default:
            return QStringLiteral("proxy");
    }
}

QString CustomProxySpec::sanitizedDisplay() const
{
    if (!isValid()) {
        return {};
    }
    const QString formattedHost = host.contains(':') ? QString("[%1]").arg(host) : host;
    const QString scheme = protocol == ProxyProtocol::Http ? QStringLiteral("http") : QStringLiteral("socks5");
    if (!username.isEmpty()) {
        return QString("%1://%2:***@%3:%4").arg(scheme, username, formattedHost).arg(port);
    }
    return QString("%1://%2:%3").arg(scheme, formattedHost).arg(port);
}

QString CustomProxySpec::toLine(bool includeCredentials) const
{
    if (!isValid()) {
        return {};
    }
    const QString formattedHost = host.contains(':') ? QString("[%1]").arg(host) : host;
    const QString prefix = (protocol == ProxyProtocol::Http) ? QStringLiteral("http://") : QString();
    if (includeCredentials && hasAuth()) {
        const QString scheme = (protocol == ProxyProtocol::Http) ? QStringLiteral("http") : QStringLiteral("socks5");
        return QString("%1://%2:%3@%4:%5").arg(scheme, username, password, formattedHost).arg(port);
    }
    return QString("%1%2:%3").arg(prefix, formattedHost).arg(port);
}

CustomProxySpec CustomProxySpec::parse(const QString& line, QString* errorMsg)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (hasUnsupportedChars(trimmed)) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Proxy entry contains whitespace or unsupported characters.");
        }
        return {};
    }

    CustomProxySpec spec;

    // Support common provider format: host:port:user:pass
    if (!trimmed.contains(QStringLiteral("://")) && !trimmed.contains('@') && !trimmed.startsWith('[')) {
        const QStringList parts = trimmed.split(':');
        if (parts.size() == 4) {
            bool okPort = false;
            const int parsedPort = parts[1].toInt(&okPort);
            quint16 validPort = 0;
            if (!parts[0].isEmpty() && okPort && isValidPortNumber(parsedPort, validPort)) {
                spec.protocol = ProxyProtocol::Auto;
                spec.host = parts[0];
                spec.port = validPort;
                spec.username = parts[2];
                spec.password = parts[3];
                return spec;
            }
        }
    }

    const bool hasExplicitScheme = trimmed.contains(QStringLiteral("://"));
    const QString normalized = hasExplicitScheme ? trimmed : (QStringLiteral("socks5://") + trimmed);
    const QUrl url(normalized, QUrl::StrictMode);
    if (!url.isValid()) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Invalid proxy URL format.");
        }
        return {};
    }

    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http") || scheme == QStringLiteral("https")) {
        spec.protocol = ProxyProtocol::Http;
    } else if (scheme == QStringLiteral("socks5") || scheme == QStringLiteral("socks")) {
        spec.protocol = hasExplicitScheme ? ProxyProtocol::Socks5 : ProxyProtocol::Auto;
    } else {
        if (errorMsg) {
            *errorMsg = QObject::tr("Unsupported proxy scheme. Use socks5://, http://, or host:port.");
        }
        return {};
    }

    const QString host = url.host();
    const int urlPort = url.port(-1);
    quint16 validPort = 0;
    if (host.isEmpty() || !isValidPortNumber(urlPort, validPort)) {
        if (errorMsg) {
            *errorMsg = QObject::tr("Proxy must specify a valid host and port (1-65535).");
        }
        return {};
    }

    spec.host = host;
    spec.port = validPort;
    spec.username = url.userName();
    spec.password = url.password();
    return spec;
}

QList<CustomProxySpec> CustomProxySpec::parseList(const QString& multilineText, QStringList* invalidLines)
{
    QList<CustomProxySpec> result;
    const QStringList lines = multilineText.split('\n');
    for (const QString& raw : lines) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('#')) {
            continue;
        }
        QString err;
        const CustomProxySpec spec = parse(trimmed, &err);
        if (spec.isValid()) {
            if (!result.contains(spec)) {
                result.append(spec);
            }
        } else if (invalidLines) {
            invalidLines->append(trimmed);
        }
    }
    return result;
}

QString CustomProxySpec::stripCredentialsFromList(const QString& multilineText)
{
    const QList<CustomProxySpec> list = parseList(multilineText);
    QStringList sanitized;
    sanitized.reserve(list.size());
    for (const CustomProxySpec& spec : list) {
        sanitized.append(spec.toLine(false));
    }
    return sanitized.join('\n');
}

LocalSocks5Relay::LocalSocks5Relay(const CustomProxySpec& upstream, QObject* parent) : QObject(parent), m_upstream(upstream) {}

LocalSocks5Relay::~LocalSocks5Relay()
{
    stop();
}

bool LocalSocks5Relay::start()
{
    if (!m_upstream.isValid()) {
        return false;
    }
    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &LocalSocks5Relay::onNewConnection);
    }
    if (m_server->isListening()) {
        return true;
    }
    return m_server->listen(QHostAddress::LocalHost, 0);
}

void LocalSocks5Relay::stop()
{
    if (m_server) {
        m_server->close();
    }
}

bool LocalSocks5Relay::isListening() const
{
    return m_server && m_server->isListening();
}

quint16 LocalSocks5Relay::listenPort() const
{
    return (m_server && m_server->isListening()) ? m_server->serverPort() : 0;
}

void LocalSocks5Relay::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (client) {
            new Socks5RelayConnection(client, m_upstream, this);
        }
    }
}

LocalGameServerTunnel::LocalGameServerTunnel(const CustomProxySpec& upstream, QString targetHost, quint16 targetPort, QObject* parent)
    : QObject(parent), m_upstream(upstream), m_targetHost(std::move(targetHost)), m_targetPort(targetPort)
{
}

LocalGameServerTunnel::~LocalGameServerTunnel()
{
    stop();
}

bool LocalGameServerTunnel::start()
{
    if (!m_upstream.isValid() || m_targetHost.trimmed().isEmpty() || m_targetPort == 0) {
        return false;
    }
    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &LocalGameServerTunnel::onNewConnection);
    }
    if (m_server->isListening()) {
        return true;
    }
    return m_server->listen(QHostAddress::LocalHost, 0);
}

void LocalGameServerTunnel::stop()
{
    if (m_server) {
        m_server->close();
    }
}

bool LocalGameServerTunnel::isListening() const
{
    return m_server && m_server->isListening();
}

quint16 LocalGameServerTunnel::listenPort() const
{
    return (m_server && m_server->isListening()) ? m_server->serverPort() : 0;
}

void LocalGameServerTunnel::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (client) {
            new GameTunnelConnection(client, m_upstream, m_targetHost, m_targetPort, this);
        }
    }
}

namespace SessionProxyManager {

bool isLocalTargetHost(const QString& host)
{
    const QString lower = host.trimmed().toLower();
    if (lower.isEmpty()) {
        return false;
    }
    return lower == QStringLiteral("localhost") || lower == QStringLiteral("127.0.0.1") || lower == QStringLiteral("::1") ||
           lower == QStringLiteral("[::1]");
}

QList<ProxyProbeResult> probeAndSortSync(const QList<CustomProxySpec>& proxies,
                                         const QString& targetHost,
                                         quint16 targetPort,
                                         int timeoutMs)
{
    if (proxies.isEmpty()) {
        return {};
    }

    const int effectiveTimeout = qBound(300, timeoutMs, 10000);
    QEventLoop loop;
    QFutureWatcher<ProxyProbeResult> watcher;
    QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::mapped(proxies, [targetHost, targetPort, effectiveTimeout](const CustomProxySpec& spec) {
        return probeSingleProxy(spec, targetHost, targetPort, effectiveTimeout);
    }));
    if (!watcher.isFinished()) {
        loop.exec();
    }
    QList<ProxyProbeResult> results = watcher.future().results();

    std::stable_sort(results.begin(), results.end(), [](const ProxyProbeResult& a, const ProxyProbeResult& b) {
        if (a.reachable != b.reachable) {
            return a.reachable;
        }
        if (!a.reachable) {
            return false;
        }
        return a.latencyMs < b.latencyMs;
    });
    return results;
}

QList<CustomProxySpec> orderProxiesByLatency(const QList<CustomProxySpec>& proxies,
                                             const QString& targetHost,
                                             quint16 targetPort,
                                             int timeoutMs,
                                             int* reachableCountOut,
                                             int* fastestMsOut)
{
    const QList<ProxyProbeResult> probed = probeAndSortSync(proxies, targetHost, targetPort, timeoutMs);
    QList<CustomProxySpec> reachable;
    QList<CustomProxySpec> unreachable;
    int fastest = -1;
    for (const ProxyProbeResult& item : probed) {
        if (item.reachable) {
            if (fastest < 0 || item.latencyMs < fastest) {
                fastest = item.latencyMs;
            }
            reachable.append(item.proxy);
        } else {
            unreachable.append(item.proxy);
        }
    }
    if (reachableCountOut) {
        *reachableCountOut = reachable.size();
    }
    if (fastestMsOut) {
        *fastestMsOut = fastest;
    }
    return reachable.isEmpty() ? unreachable : reachable;
}

bool isConnectionFailureLogLine(const QString& line)
{
    const QString lower = line.toLower();
    // Ignore non-gameplay background services so they never abort an active server join.
    if (lower.contains(QStringLiteral("narrator")) || lower.contains(QStringLiteral("telemetry")) ||
        lower.contains(QStringLiteral("realms")) || lower.contains(QStringLiteral("discovery.minecraftservices.com")) ||
        lower.contains(QStringLiteral("minecraftservices.com")) || lower.contains(QStringLiteral("textures.minecraft.net")) ||
        lower.contains(QStringLiteral("api.mojang.com"))) {
        return false;
    }
    if (lower.contains(QStringLiteral("failed to connect to the server")) ||
        lower.contains(QStringLiteral("connecttimeoutexception")) ||
        lower.contains(QStringLiteral("annotatedconnectexception")) ||
        lower.contains(QStringLiteral("unknownhostexception")) ||
        lower.contains(QStringLiteral("connection timed out: getsockopt")) ||
        lower.contains(QStringLiteral("connection refused: getsockopt")) ||
        lower.contains(QStringLiteral("[proxy tunnel]"))) {
        return true;
    }
    if (lower.contains(QStringLiteral("io.netty.")) &&
        (lower.contains(QStringLiteral("connection refused")) || lower.contains(QStringLiteral("connection timed out")) ||
         lower.contains(QStringLiteral("connection reset")))) {
        return true;
    }
    return false;
}

}  // namespace SessionProxyManager

#include "SessionProxyManager.moc"
