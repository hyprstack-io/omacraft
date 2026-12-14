// Copied from REKTify (src/wazuhsource.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QDateTime>
#include <functional>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QUrl>

#include "rk_sources.h"

class QNetworkReply;

// Reads this host's results from the Wazuh manager API as a read-only user.
//
// Settings come from ~/.config/rektify/wazuh.json (written by the Wazuh
// deployment's create-hub-user.sh): url, user, agent and pin. The password
// lives in the login keyring (secret-tool, service=rektify account=wazuh-api)
// and is only held in memory long enough to log in. The API's certificate is
// self-signed, so every connection must present the public key named by pin;
// nothing else is trusted, even a certificate a public CA would accept.
class WazuhSource : public QObject {
    Q_OBJECT

public:
    enum class State { Unconfigured, Idle, Loading, Ready, Failed };

    explicit WazuhSource(const QString &configPath, QObject *parent = nullptr);
    ~WazuhSource() override;

    void refresh();

    State state() const { return m_state; }
    QString error() const { return m_error; }
    QString agentName() const { return m_agent; }
    QString agentId() const { return m_agentId; }
    QDateTime fetchedAt() const { return m_fetchedAt; }
    const QVector<ScaPolicy> &policies() const { return m_policies; }
    const QVector<ScaFinding> &findings() const { return m_findings; }
    const QVector<FimFile> &changedFiles() const { return m_files; }
    QString configPath() const { return m_configPath; }

    // Reads the config file; false (with error()) if it's missing or unusable.
    bool loadConfig();

signals:
    void changed();

private:
    using Handler = std::function<void(const QByteArray &)>;
    void get(const QString &path, Handler done);
    void request(QNetworkReply *reply, Handler done);
    bool pinMatches(QNetworkReply *reply) const;
    void fail(const QString &message);
    void finishIfDone();
    void lookupPassword(const QString &service, int generation);
    void authenticate(QByteArray password);

    QString m_configPath;
    QUrl m_url;
    QString m_user;
    QString m_agent;
    QString m_pin;

    QNetworkAccessManager m_network;
    QProcess m_secret;
    QByteArray m_token;
    int m_generation = 0;
    int m_pending = 0;

    State m_state = State::Unconfigured;
    QString m_error;
    QString m_agentId;
    QDateTime m_fetchedAt;
    QVector<ScaPolicy> m_policies;
    QVector<ScaFinding> m_findings;
    QVector<FimFile> m_files;
    QVector<ScaPolicy> m_nextPolicies;
    QVector<ScaFinding> m_nextFindings;
    QVector<FimFile> m_nextFiles;
};
