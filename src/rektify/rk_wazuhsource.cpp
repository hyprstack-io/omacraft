// Copied from REKTify (src/wazuhsource.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_wazuhsource.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QUrlQuery>

namespace {

constexpr int kTimeoutMs = 20000;

// Overwrites a secret before the buffer is freed, so it doesn't linger in
// memory the allocator hands out again.
void wipe(QByteArray &secret) {
    secret.fill('\0');
    secret.clear();
}

}  // namespace

WazuhSource::~WazuhSource() {
    // A QProcess that dies with its owner waits for the process and emits finished
    // from its own destructor, after this object is half gone. Unhook first.
    disconnect(&m_secret, nullptr, this, nullptr);
    if (m_secret.state() != QProcess::NotRunning) {
        m_secret.kill();
        m_secret.waitForFinished(1000);
    }
}

WazuhSource::WazuhSource(const QString &configPath, QObject *parent)
    : QObject(parent), m_configPath(configPath) {
    if (loadConfig())
        m_state = State::Idle;
}

bool WazuhSource::loadConfig() {
    QFile file(m_configPath);
    if (!file.exists()) {
        m_error = QString("Not set up. In a terminal, run `rektify-wazuh all` to run Wazuh on this computer "
                          "and connect it, or `rektify-wazuh connect` for a Wazuh you already run (it writes %1).")
                      .arg(m_configPath);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = QString("Can't read %1: %2").arg(m_configPath, file.errorString());
        return false;
    }
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    m_url = QUrl(o.value("url").toString());
    m_user = o.value("user").toString();
    m_agent = o.value("agent").toString();
    m_pin = o.value("pin").toString();
    // Only talk to the API over TLS on this machine: the read-only password
    // and this host's weaknesses shouldn't travel anywhere else.
    const QString host = m_url.host();
    if (m_url.scheme() != "https" || (host != "127.0.0.1" && host != "localhost" && host != "::1")) {
        m_error = QString("%1 must point at https://127.0.0.1 (the Wazuh API on this machine).").arg(m_configPath);
        return false;
    }
    if (m_user.isEmpty() || m_agent.isEmpty() || !m_pin.startsWith("sha256//")) {
        m_error = QString("%1 is missing url, user, agent or pin. Run `rektify-wazuh connect` again.").arg(m_configPath);
        return false;
    }
    m_error.clear();
    return true;
}

void WazuhSource::refresh() {
    if (m_state == State::Loading)
        return;
    if (!loadConfig()) {
        m_state = State::Unconfigured;
        emit changed();
        return;
    }
    ++m_generation;
    m_state = State::Loading;
    m_error.clear();
    m_token.clear();
    m_nextPolicies.clear();
    m_nextFindings.clear();
    m_nextFiles.clear();
    emit changed();

    lookupPassword("rektify", m_generation);
}

// secret-tool prints the password on stdout; argv only names the entry.
// Passwords stored before the HyprSec -> REKTify rename are under "hyprsec".
void WazuhSource::lookupPassword(const QString &service, int generation) {
    m_secret.disconnect();
    connect(&m_secret, &QProcess::finished, this, [this, generation, service](int code) {
        if (generation != m_generation)
            return;
        QByteArray password = m_secret.readAllStandardOutput();
        if (code != 0 || password.isEmpty()) {
            wipe(password);
            if (service != "hyprsec") {
                lookupPassword("hyprsec", generation);
                return;
            }
            fail("The Wazuh API password isn't in your keyring (service rektify, account wazuh-api). Run "
                 "`rektify-wazuh connect`, and make sure the keyring is unlocked.");
            return;
        }
        authenticate(password);
    });
    connect(&m_secret, &QProcess::errorOccurred, this, [this, generation](QProcess::ProcessError e) {
        if (generation == m_generation && e == QProcess::FailedToStart)
            fail("secret-tool is missing; install libsecret.");
    });
    m_secret.start("secret-tool", {"lookup", "service", service, "account", "wazuh-api"});
    m_secret.closeWriteChannel();
}

void WazuhSource::authenticate(QByteArray password) {
    QUrl url = m_url;
    url.setPath("/security/user/authenticate");
    url.setQuery("raw=true");
    QNetworkRequest req(url);
    req.setTransferTimeout(kTimeoutMs);
    QByteArray credentials = m_user.toUtf8() + ':' + password;
    req.setRawHeader("Authorization", "Basic " + credentials.toBase64());
    wipe(credentials);
    wipe(password);

    m_pending = 1;
    request(m_network.post(req, QByteArray()), [this](const QByteArray &body) {
        m_token = body.trimmed();
        get(QString("/agents?name=%1&select=id,name,status").arg(QString(QUrl::toPercentEncoding(m_agent))),
            [this](const QByteArray &agents) {
                m_agentId = Sources::parseAgentId(agents, m_agent);
                if (m_agentId.isEmpty()) {
                    fail(QString("Wazuh has no agent named \"%1\". Enroll this computer (`rektify-wazuh agent`) or "
                                 "set \"agent\" in %2.").arg(m_agent, m_configPath));
                    return;
                }
                get("/sca/" + m_agentId, [this](const QByteArray &policies) {
                    m_nextPolicies = Sources::parseScaPolicies(policies);
                    for (const auto &policy : std::as_const(m_nextPolicies))
                        get(QString("/sca/%1/checks/%2?result=failed&limit=500").arg(m_agentId, policy.id),
                            [this](const QByteArray &checks) { m_nextFindings += Sources::parseScaChecks(checks); });
                });
                // changes counts every version FIM has recorded, the baseline
                // included, so more than one means the file changed since.
                get(QString("/syscheck/%1?q=changes>1&limit=500&sort=-date&select=file,changes,date,mtime,sha256,perm,uname,type")
                        .arg(m_agentId),
                    [this](const QByteArray &files) { m_nextFiles = Sources::parseFim(files); });
            });
    });
}

void WazuhSource::get(const QString &path, Handler done) {
    QUrl url = m_url;
    const int q = path.indexOf('?');
    url.setPath(q < 0 ? path : path.left(q));
    if (q >= 0)
        url.setQuery(path.mid(q + 1));
    QNetworkRequest req(url);
    req.setTransferTimeout(kTimeoutMs);
    req.setRawHeader("Authorization", "Bearer " + m_token);
    ++m_pending;
    request(m_network.get(req), std::move(done));
}

bool WazuhSource::pinMatches(QNetworkReply *reply) const {
    return Sources::publicKeyPin(reply->sslConfiguration().peerCertificate()) == m_pin;
}

void WazuhSource::request(QNetworkReply *reply, Handler done) {
    const int generation = m_generation;
    // The certificate is self-signed, so Qt reports errors; accept them only
    // for the pinned key. encrypted() covers a certificate Qt would trust
    // anyway, which must still carry the pinned key.
    connect(reply, &QNetworkReply::sslErrors, this, [this, reply](const QList<QSslError> &) {
        if (pinMatches(reply))
            reply->ignoreSslErrors();
    });
    connect(reply, &QNetworkReply::encrypted, this, [this, reply] {
        if (!pinMatches(reply))
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, done = std::move(done)] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        --m_pending;
        if (m_state != State::Loading)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            QString detail = reply->errorString();
            if (!reply->sslConfiguration().peerCertificate().isNull() && !pinMatches(reply))
                detail = "the API's certificate doesn't match the pinned key. If you regenerated the Wazuh "
                         "certificates, run `rektify-wazuh connect` again.";
            else if (status == 401)
                detail = "the hub's API user was rejected. Run `rektify-wazuh connect` to reset it.";
            else if (reply->error() == QNetworkReply::ConnectionRefusedError)
                detail = "nothing is listening. Is Wazuh running (`rektify-wazuh status`) with port "
                         "55000 published on 127.0.0.1?";
            fail("Couldn't read from Wazuh: " + detail);
            return;
        }
        done(reply->readAll());
        finishIfDone();
    });
}

void WazuhSource::finishIfDone() {
    if (m_pending > 0 || m_state != State::Loading)
        return;
    m_policies = m_nextPolicies;
    m_findings = m_nextFindings;
    m_files = m_nextFiles;
    m_fetchedAt = QDateTime::currentDateTime();
    m_token.fill('\0');
    m_token.clear();
    m_state = State::Ready;
    emit changed();
}

void WazuhSource::fail(const QString &message) {
    ++m_generation;  // drop the answers still in flight
    m_pending = 0;
    m_token.fill('\0');
    m_token.clear();
    m_error = message;
    m_state = State::Failed;
    emit changed();
}
