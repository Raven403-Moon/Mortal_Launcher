// SPDX-License-Identifier: GPL-3.0-only

#include <QCoreApplication>
#include <QDataStream>
#include <QEventLoop>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <io/stream_writer.h>
#include <tag_compound.h>
#include <tag_list.h>
#include <tag_string.h>
#include <sstream>

#include "launch/MultiLaunchOptions.h"
#include "net/SessionProxyManager.h"

namespace {

class MockSocks5Server : public QTcpServer {
    Q_OBJECT
   public:
    explicit MockSocks5Server(int delayMs, bool requireAuth, QObject* parent = nullptr)
        : QTcpServer(parent), m_delayMs(delayMs), m_requireAuth(requireAuth)
    {
        connect(this, &QTcpServer::newConnection, this, &MockSocks5Server::handleConn);
    }

   private slots:
    void handleConn()
    {
        while (hasPendingConnections()) {
            QTcpSocket* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s]() {
                QByteArray buf = s->property("buf").toByteArray();
                buf.append(s->readAll());
                int stage = s->property("stage").toInt();

                if (stage == 0 && buf.size() >= 3) {
                    const int nMethods = static_cast<unsigned char>(buf[1]);
                    if (buf.size() < 2 + nMethods) {
                        s->setProperty("buf", buf);
                        return;
                    }
                    buf.remove(0, 2 + nMethods);
                    auto sendGreetingReply = [this, s]() {
                        if (m_requireAuth) {
                            const char resp[2] = { 0x05, 0x02 };
                            s->write(resp, 2);
                            s->setProperty("stage", 1);
                        } else {
                            const char resp[2] = { 0x05, 0x00 };
                            s->write(resp, 2);
                            s->setProperty("stage", 2);
                        }
                    };
                    if (m_delayMs > 0) {
                        s->setProperty("buf", buf);
                        s->setProperty("stage", -1);
                        QTimer::singleShot(m_delayMs, s, sendGreetingReply);
                        return;
                    }
                    sendGreetingReply();
                    stage = s->property("stage").toInt();
                }

                if (stage == 1 && buf.size() >= 3) {
                    const int uLen = static_cast<unsigned char>(buf[1]);
                    if (buf.size() < 3 + uLen) {
                        s->setProperty("buf", buf);
                        s->setProperty("stage", stage);
                        return;
                    }
                    const int pLen = static_cast<unsigned char>(buf[2 + uLen]);
                    if (buf.size() < 3 + uLen + pLen) {
                        s->setProperty("buf", buf);
                        s->setProperty("stage", stage);
                        return;
                    }
                    const QByteArray u = buf.mid(2, uLen);
                    const QByteArray p = buf.mid(3 + uLen, pLen);
                    buf.remove(0, 3 + uLen + pLen);
                    const bool ok = (u == "alice" && p == "secret");
                    const char authResp[2] = { 0x01, static_cast<char>(ok ? 0x00 : 0x01) };
                    s->write(authResp, 2);
                    stage = 2;
                }

                if (stage == 2 && buf.size() >= 6) {
                    const char connOk[10] = { 0x05, 0x00, 0x00, 0x01, 127, 0, 0, 1, 0, 80 };
                    s->write(connOk, 10);
                    buf.clear();
                    stage = 3;
                }

                if (stage == 3 && !buf.isEmpty()) {
                    s->write(buf);
                    buf.clear();
                }

                s->setProperty("buf", buf);
                s->setProperty("stage", stage);
            });
            connect(s, &QTcpSocket::disconnected, s, &QTcpSocket::deleteLater);
        }
    }

   private:
    int m_delayMs = 0;
    bool m_requireAuth = false;
};

class MockHttpConnectServer : public QTcpServer {
    Q_OBJECT
   public:
    explicit MockHttpConnectServer(QByteArray expectedAuthB64, QObject* parent = nullptr)
        : QTcpServer(parent), m_expectedAuthB64(std::move(expectedAuthB64))
    {
        connect(this, &QTcpServer::newConnection, this, &MockHttpConnectServer::handleConn);
    }

   private slots:
    void handleConn()
    {
        while (hasPendingConnections()) {
            QTcpSocket* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s]() {
                QByteArray buf = s->property("buf").toByteArray();
                buf.append(s->readAll());
                bool established = s->property("established").toBool();
                if (!established) {
                    if (!buf.isEmpty() && static_cast<unsigned char>(buf[0]) == 0x05) {
                        s->write("HTTP/1.1 400 Bad Request\r\n\r\n");
                        s->close();
                        return;
                    }
                    const int endIdx = buf.indexOf("\r\n\r\n");
                    if (endIdx < 0) {
                        s->setProperty("buf", buf);
                        return;
                    }
                    const QByteArray hdr = buf.left(endIdx + 4);
                    buf.remove(0, endIdx + 4);
                    if (!m_expectedAuthB64.isEmpty() && !hdr.contains("Proxy-Authorization: Basic " + m_expectedAuthB64)) {
                        s->write("HTTP/1.1 407 Proxy Authentication Required\r\n\r\n");
                        s->close();
                        return;
                    }
                    s->write("HTTP/1.1 200 Connection Established\r\n\r\n");
                    s->setProperty("established", true);
                    established = true;
                }
                if (established && !buf.isEmpty()) {
                    s->write(buf);
                    buf.clear();
                }
                s->setProperty("buf", buf);
            });
            connect(s, &QTcpSocket::disconnected, s, &QTcpSocket::deleteLater);
        }
    }

   private:
    QByteArray m_expectedAuthB64;
};

}  // namespace

class SessionProxyTest : public QObject {
    Q_OBJECT

   private slots:
    void test_parseAndStripCredentials()
    {
        QString err;
        const CustomProxySpec p1 = CustomProxySpec::parse("192.168.1.5:1080", &err);
        QVERIFY(p1.isValid());
        QCOMPARE(p1.host, QStringLiteral("192.168.1.5"));
        QCOMPARE(p1.port, quint16(1080));
        QVERIFY(!p1.hasAuth());

        const CustomProxySpec p2 = CustomProxySpec::parse("socks5://user1:pass2@10.0.0.2:9050", &err);
        QVERIFY(p2.isValid());
        QCOMPARE(p2.username, QStringLiteral("user1"));
        QCOMPARE(p2.password, QStringLiteral("pass2"));
        QCOMPARE(p2.sanitizedDisplay(), QStringLiteral("socks5://user1:***@10.0.0.2:9050"));

        const CustomProxySpec p3 = CustomProxySpec::parse("10.0.0.3:1081:bob:pw", &err);
        QVERIFY(p3.isValid());
        QCOMPARE(p3.host, QStringLiteral("10.0.0.3"));
        QCOMPARE(p3.port, quint16(1081));
        QCOMPARE(p3.username, QStringLiteral("bob"));
        QCOMPARE(p3.password, QStringLiteral("pw"));

        const CustomProxySpec httpSpec = CustomProxySpec::parse("http://user1:pass2@gw.vital-data.io:8888", &err);
        QVERIFY(httpSpec.isValid());
        QCOMPARE(httpSpec.protocol, ProxyProtocol::Http);
        QCOMPARE(httpSpec.host, QStringLiteral("gw.vital-data.io"));
        QCOMPARE(httpSpec.port, quint16(8888));

        const CustomProxySpec bad = CustomProxySpec::parse("ftp://1.2.3.4:21", &err);
        QVERIFY(!bad.isValid());

        const QString stripped = CustomProxySpec::stripCredentialsFromList("socks5://user1:pass2@10.0.0.2:9050\n10.0.0.3:1081:bob:pw");
        QCOMPARE(stripped, QStringLiteral("10.0.0.2:9050\n10.0.0.3:1081"));
    }

    void test_connectionFailureLogMatching()
    {
        QVERIFY(SessionProxyManager::isConnectionFailureLogLine("[Render thread/ERROR]: io.netty.channel.ConnectTimeoutException: connection timed out"));
        QVERIFY(SessionProxyManager::isConnectionFailureLogLine("Failed to connect to the server: Connection refused"));
        QVERIFY(SessionProxyManager::isConnectionFailureLogLine("[Proxy Tunnel] Failed to start local game tunnel"));
        QVERIFY(!SessionProxyManager::isConnectionFailureLogLine(
            "com.mojang.authlib.exceptions.MinecraftClientException: Failed to read from https://discovery.minecraftservices.com/minecraft/client due to SOCKS server general failure"));
        QVERIFY(!SessionProxyManager::isConnectionFailureLogLine(
            "com.mojang.realmsclient.exception.RealmsServiceException: Realms service error (500) with message 'Could not connect to Realms: SOCKS server general failure'"));
        QVERIFY(!SessionProxyManager::isConnectionFailureLogLine("[Render thread/INFO]: Narrator library loaded"));
    }

    void test_probeAndSortOrdersFastestFirst()
    {
        MockSocks5Server slowSrv(250, false);
        MockSocks5Server fastSrv(0, false);
        QVERIFY(slowSrv.listen(QHostAddress::LocalHost, 0));
        QVERIFY(fastSrv.listen(QHostAddress::LocalHost, 0));

        QTcpServer closedProbe;
        QVERIFY(closedProbe.listen(QHostAddress::LocalHost, 0));
        const quint16 deadPort = closedProbe.serverPort();
        closedProbe.close();

        const QList<CustomProxySpec> input = {
            CustomProxySpec::parse(QString("127.0.0.1:%1").arg(deadPort)),
            CustomProxySpec::parse(QString("127.0.0.1:%1").arg(slowSrv.serverPort())),
            CustomProxySpec::parse(QString("127.0.0.1:%1").arg(fastSrv.serverPort())),
        };

        const QList<ProxyProbeResult> ranked = SessionProxyManager::probeAndSortSync(input, QStringLiteral("127.0.0.1"), 25565, 1500);
        QCOMPARE(ranked.size(), 3);
        QVERIFY(ranked[0].reachable);
        QCOMPARE(ranked[0].proxy.port, fastSrv.serverPort());
        QVERIFY(ranked[1].reachable);
        QCOMPARE(ranked[1].proxy.port, slowSrv.serverPort());
        QVERIFY(ranked[0].latencyMs <= ranked[1].latencyMs);
        QVERIFY(!ranked[2].reachable);
        QCOMPARE(ranked[2].proxy.port, deadPort);
    }

    void test_localSocks5RelayWithAuth()
    {
        MockSocks5Server authUpstream(0, true);
        QVERIFY(authUpstream.listen(QHostAddress::LocalHost, 0));

        const CustomProxySpec upstream = CustomProxySpec::parse(QString("socks5://alice:secret@127.0.0.1:%1").arg(authUpstream.serverPort()));
        QVERIFY(upstream.isValid());
        LocalSocks5Relay relay(upstream);
        QVERIFY(relay.start());
        QVERIFY(relay.listenPort() > 0);

        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, relay.listenPort());
        QVERIFY(QTest::qWaitFor([&]() { return client.state() == QAbstractSocket::ConnectedState; }, 1000));

        client.write(QByteArray::fromHex("050100"));
        QVERIFY(QTest::qWaitFor([&]() { return client.bytesAvailable() >= 2; }, 1000));
        QCOMPARE(client.read(2), QByteArray::fromHex("0500"));

        client.write(QByteArray::fromHex("050100017f0000010050"));
        QVERIFY(QTest::qWaitFor([&]() { return client.bytesAvailable() >= 2; }, 1000));
        const QByteArray connRep = client.readAll();
        QVERIFY(connRep.size() >= 2);
        QCOMPARE(connRep[1], char(0x00));

        client.write("PING_RELAY");
        QVERIFY(QTest::qWaitFor([&]() { return client.bytesAvailable() >= 10; }, 1000));
        QCOMPARE(client.readAll(), QByteArray("PING_RELAY"));
    }

    void test_autoHttpConnectRelayAndGameTunnel()
    {
        const QByteArray expectedB64 = QByteArray("alice:secret").toBase64();
        MockHttpConnectServer httpProxy(expectedB64);
        QVERIFY(httpProxy.listen(QHostAddress::LocalHost, 0));

        // Scheme-less user:pass@host:port should auto-detect HTTP CONNECT fallback
        const CustomProxySpec autoSpec = CustomProxySpec::parse(QString("alice:secret@127.0.0.1:%1").arg(httpProxy.serverPort()));
        QVERIFY(autoSpec.isValid());
        QCOMPARE(autoSpec.protocol, ProxyProtocol::Auto);

        LocalSocks5Relay relay(autoSpec);
        QVERIFY(relay.start());
        QTcpSocket socksClient;
        socksClient.connectToHost(QHostAddress::LocalHost, relay.listenPort());
        QVERIFY(QTest::qWaitFor([&]() { return socksClient.state() == QAbstractSocket::ConnectedState; }, 1000));
        socksClient.write(QByteArray::fromHex("050100"));
        QVERIFY(QTest::qWaitFor([&]() { return socksClient.bytesAvailable() >= 2; }, 1000));
        QCOMPARE(socksClient.read(2), QByteArray::fromHex("0500"));
        socksClient.write(QByteArray::fromHex("050100017f0000010050"));
        QVERIFY(QTest::qWaitFor([&]() { return socksClient.bytesAvailable() >= 10; }, 1000));
        QCOMPARE(socksClient.read(10)[1], char(0x00));
        socksClient.write("HTTP_VIA_SOCKS_RELAY");
        QVERIFY(QTest::qWaitFor([&]() { return socksClient.bytesAvailable() >= 20; }, 1000));
        QCOMPARE(socksClient.readAll(), QByteArray("HTTP_VIA_SOCKS_RELAY"));

        LocalGameServerTunnel tunnel(autoSpec, QStringLiteral("play.example.com"), 25565);
        QVERIFY(tunnel.start());
        QTcpSocket gameClient;
        gameClient.connectToHost(QHostAddress::LocalHost, tunnel.listenPort());
        QVERIFY(QTest::qWaitFor([&]() { return gameClient.state() == QAbstractSocket::ConnectedState; }, 1000));
        gameClient.write("MC_GAME_STREAM");
        QVERIFY(QTest::qWaitFor([&]() { return gameClient.bytesAvailable() >= 14; }, 1000));
        QCOMPARE(gameClient.readAll(), QByteArray("MC_GAME_STREAM"));
    }

    void test_loadSavedServersNbt()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        nbt::tag_compound root;
        nbt::tag_list list;
        nbt::tag_compound s1;
        s1.put("name", nbt::tag_string("Lobby"));
        s1.put("ip", nbt::tag_string("play.example.com:25565"));
        nbt::tag_compound s2;
        s2.put("name", nbt::tag_string("TestNode"));
        s2.put("ip", nbt::tag_string("10.0.0.5"));
        list.push_back(std::move(s1));
        list.push_back(std::move(s2));
        root.put("servers", std::move(list));

        std::ostringstream out;
        nbt::io::write_tag("", root, out);
        const std::string bytes = out.str();

        QFile f(dir.filePath("servers.dat"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes.data(), static_cast<qint64>(bytes.size()));
        f.close();

        const QList<SavedServerEntry> loaded = MultiLaunchOptions::loadSavedServers(dir.path());
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded[0].name, QStringLiteral("Lobby"));
        QCOMPARE(loaded[0].address, QStringLiteral("play.example.com:25565"));
        QCOMPARE(loaded[1].name, QStringLiteral("TestNode"));
        QCOMPARE(loaded[1].address, QStringLiteral("10.0.0.5"));
    }
};

QTEST_MAIN(SessionProxyTest)

#include "SessionProxy_test.moc"
