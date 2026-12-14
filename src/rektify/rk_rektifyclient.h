// Copied from REKTify (src/rektifyclient.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>
#include <functional>

// The link and email-header scanners.
//
// Runs the bundled scanner server (node server.cjs, built from the REKTify
// web app's source)
// on a free loopback port with a random per-session token, and calls its API.
// The server only answers requests that carry that token and are addressed to
// 127.0.0.1:<port>, and it refuses to scan private or loopback addresses.
class RektifyClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString activity READ activity NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString location READ location NOTIFY changed)
    Q_PROPERTY(QVariantMap lastScan READ lastScan NOTIFY changed)
    Q_PROPERTY(QVariantMap lastEmail READ lastEmail NOTIFY changed)

public:
    // libDir holds server.cjs; empty means search REKTIFY_LIB_DIR, then
    // ~/.config/rektify/hub.json's "rektifyLibDir", then the source tree's
    // scanner/ when running from a build, then /usr/lib/rektify/scanner.
    explicit RektifyClient(const QString &libDir = {}, QObject *parent = nullptr);
    ~RektifyClient() override;

    bool available() const { return !m_serverScript.isEmpty() && !m_node.isEmpty(); }
    bool busy() const { return !m_activity.isEmpty(); }
    QString activity() const { return m_activity; }
    QString error() const { return m_error; }
    QString location() const { return m_serverScript; }
    QVariantMap lastScan() const { return m_lastScan; }
    QVariantMap lastEmail() const { return m_lastEmail; }

    Q_INVOKABLE void scanUrl(const QString &url);
    Q_INVOKABLE void analyzeHeaders(const QString &headers);
    Q_INVOKABLE void clearError();

signals:
    void changed();
    void scanFinished(const QVariantMap &result);
    void emailFinished(const QVariantMap &result);

private:
    void locate(const QString &libDir);
    void ensureServer(std::function<void()> ready);
    void post(const QString &path, const QJsonObject &body, std::function<void(const QJsonObject &)> done);
    void setError(const QString &text);
    void stop();

    QString m_serverScript;
    QString m_node;
    QProcess m_server;
    int m_port = 0;
    QByteArray m_token;
    bool m_ready = false;
    bool m_stopping = false;
    QTimer m_health;
    int m_healthTries = 0;
    QVector<std::function<void()>> m_waiting;

    QNetworkAccessManager m_network;
    QString m_activity;
    QString m_error;
    QVariantMap m_lastScan;
    QVariantMap m_lastEmail;
};
