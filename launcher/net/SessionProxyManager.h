// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtGlobal>

class QTcpServer;

struct CustomProxySpec {
    QString host;
    quint16 port = 1080;
    QString username;
    QString password;

    bool isValid() const { return !host.trimmed().isEmpty() && port > 0; }
    bool hasAuth() const { return !username.isEmpty() || !password.isEmpty(); }

    QString sanitizedDisplay() const;
    QString toLine(bool includeCredentials = false) const;

    static CustomProxySpec parse(const QString& line, QString* errorMsg = nullptr);
    static QList<CustomProxySpec> parseList(const QString& multilineText, QStringList* invalidLines = nullptr);
    static QString stripCredentialsFromList(const QString& multilineText);

    bool operator==(const CustomProxySpec& other) const
    {
        return host == other.host && port == other.port && username == other.username && password == other.password;
    }
};

struct ProxyProbeResult {
    CustomProxySpec proxy;
    bool reachable = false;
    int latencyMs = -1;
    QString error;
};

class LocalSocks5Relay : public QObject {
    Q_OBJECT

   public:
    explicit LocalSocks5Relay(const CustomProxySpec& upstream, QObject* parent = nullptr);
    ~LocalSocks5Relay() override;

    bool start();
    void stop();
    bool isListening() const;
    quint16 listenPort() const;
    const CustomProxySpec& upstream() const { return m_upstream; }

   private slots:
    void onNewConnection();

   private:
    CustomProxySpec m_upstream;
    QTcpServer* m_server = nullptr;
};

namespace SessionProxyManager {

QList<ProxyProbeResult> probeAndSortSync(const QList<CustomProxySpec>& proxies,
                                         const QString& targetHost = QString(),
                                         quint16 targetPort = 25565,
                                         int timeoutMs = 2500);

QList<CustomProxySpec> orderProxiesByLatency(const QList<CustomProxySpec>& proxies,
                                             const QString& targetHost = QString(),
                                             quint16 targetPort = 25565,
                                             int timeoutMs = 2500,
                                             int* reachableCountOut = nullptr,
                                             int* fastestMsOut = nullptr);

bool isConnectionFailureLogLine(const QString& line);

}  // namespace SessionProxyManager
