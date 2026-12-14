// Copied from REKTify (src/rektifyclient.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_rektifyclient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpServer>

namespace {

constexpr int kHealthIntervalMs = 250;
constexpr int kHealthTries = 60;
constexpr int kScanTimeoutMs = 60000;

QString hubConfigLibDir() {
    QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rektify/hub.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().value("rektifyLibDir").toString();
}

int freeLoopbackPort() {
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0))
        return 0;
    const int port = probe.serverPort();
    probe.close();
    return port;
}

}  // namespace

RektifyClient::RektifyClient(const QString &libDir, QObject *parent) : QObject(parent) {
    locate(libDir);
    m_server.setProcessChannelMode(QProcess::MergedChannels);
    // The scanner logs every request; only the tail matters, when it fails to start.
    connect(&m_server, &QProcess::readyRead, this, [this] {
        const QByteArray out = m_server.readAll();
        Q_UNUSED(out)
    });
    connect(&m_server, &QProcess::finished, this, [this](int code) {
        if (std::exchange(m_stopping, false))
            return;
        const bool wasReady = m_ready;
        m_ready = false;
        m_health.stop();
        if (!m_waiting.isEmpty() || wasReady) {
            m_waiting.clear();
            m_activity.clear();
            setError(QString("The link scanner stopped (exit %1).").arg(code));
        }
    });
    m_health.setInterval(kHealthIntervalMs);
    connect(&m_health, &QTimer::timeout, this, [this] {
        if (++m_healthTries > kHealthTries) {
            m_health.stop();
            stop();
            m_waiting.clear();
            m_activity.clear();
            setError("The link scanner didn't start within 15 seconds.");
            return;
        }
        QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1/api/health").arg(m_port)));
        req.setRawHeader("X-Rektify-Token", m_token);
        req.setTransferTimeout(1000);
        auto *reply = m_network.get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            if (m_ready || reply->error() != QNetworkReply::NoError)
                return;
            m_ready = true;
            m_health.stop();
            const auto waiting = m_waiting;
            m_waiting.clear();
            for (const auto &callback : waiting)
                callback();
        });
    });
}

RektifyClient::~RektifyClient() {
    stop();
}

void RektifyClient::locate(const QString &libDir) {
    QStringList candidates;
    if (!libDir.isEmpty())
        candidates << libDir;
    else
        candidates << qEnvironmentVariable("REKTIFY_LIB_DIR") << hubConfigLibDir()
                   << QCoreApplication::applicationDirPath() + "/../scanner" << "/usr/lib/rektify/scanner";
    for (const auto &dir : candidates) {
        if (!dir.isEmpty() && QFileInfo(dir + "/server.cjs").isFile()) {
            m_serverScript = QDir(dir).absoluteFilePath("server.cjs");
            break;
        }
    }
    m_node = QStandardPaths::findExecutable("node");
    if (m_node.isEmpty() && QFileInfo("/usr/bin/node").isExecutable())
        m_node = "/usr/bin/node";
    if (m_serverScript.isEmpty())
        m_error = "The link scanner is missing. Reinstall the rektify package, or set \"rektifyLibDir\" in "
                  "~/.config/rektify/hub.json to a folder holding the scanner's server.cjs.";
    else if (m_node.isEmpty())
        m_error = "The link scanner needs Node.js (the nodejs package).";
}

void RektifyClient::ensureServer(std::function<void()> ready) {
    if (m_ready) {
        ready();
        return;
    }
    m_waiting << std::move(ready);
    if (m_server.state() != QProcess::NotRunning)
        return;

    m_port = freeLoopbackPort();
    if (m_port == 0) {
        m_waiting.clear();
        m_activity.clear();
        setError("No free local port for the link scanner.");
        return;
    }
    QByteArray raw(32, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(raw.data()), raw.size() / 4);
    m_token = raw.toHex();

    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("NODE_ENV", "production");
    env.insert("REKTIFY_HOST", "127.0.0.1");
    env.insert("REKTIFY_PORT", QString::number(m_port));
    env.insert("REKTIFY_TOKEN", QString::fromLatin1(m_token));
    env.insert("REKTIFY_WEB_ROOT", QFileInfo(m_serverScript).absolutePath() + "/web");
    m_server.setProcessEnvironment(env);
    m_server.setWorkingDirectory(QFileInfo(m_serverScript).absolutePath());
    m_server.start(m_node, {m_serverScript});
    m_server.closeWriteChannel();
    m_healthTries = 0;
    m_health.start();
}

void RektifyClient::post(const QString &path, const QJsonObject &body, std::function<void(const QJsonObject &)> done) {
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1%2").arg(m_port).arg(path)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("X-Rektify-Token", m_token);
    req.setTransferTimeout(kScanTimeoutMs);
    auto *reply = m_network.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, done = std::move(done)] {
        reply->deleteLater();
        const auto o = QJsonDocument::fromJson(reply->readAll()).object();
        m_activity.clear();
        if (!o.value("error").toString().isEmpty()) {
            setError(o.value("error").toString());
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            setError("The link scanner didn't answer: " + reply->errorString());
            return;
        }
        m_error.clear();
        done(o.value("result").toObject());
        emit changed();
    });
}

void RektifyClient::scanUrl(const QString &url) {
    const QString target = url.trimmed();
    if (target.isEmpty() || busy())
        return;
    if (!available()) {
        emit changed();
        return;
    }
    m_activity = "Scanning " + target;
    m_error.clear();
    emit changed();
    ensureServer([this, target] {
        post("/api/scan", QJsonObject{{"url", target}}, [this](const QJsonObject &result) {
            m_lastScan = result.toVariantMap();
            emit scanFinished(m_lastScan);
        });
    });
}

void RektifyClient::analyzeHeaders(const QString &headers) {
    if (headers.trimmed().isEmpty() || busy())
        return;
    if (!available()) {
        emit changed();
        return;
    }
    m_activity = "Checking the email headers";
    m_error.clear();
    emit changed();
    ensureServer([this, headers] {
        post("/api/validate-email-headers", QJsonObject{{"headers", headers}}, [this](const QJsonObject &result) {
            m_lastEmail = result.toVariantMap();
            emit emailFinished(m_lastEmail);
        });
    });
}

void RektifyClient::clearError() {
    setError({});
}

void RektifyClient::setError(const QString &text) {
    m_error = text;
    emit changed();
}

void RektifyClient::stop() {
    if (m_server.state() == QProcess::NotRunning)
        return;
    // Stopping on purpose isn't a failure worth reporting.
    m_ready = false;
    m_waiting.clear();
    m_stopping = true;
    m_server.terminate();
    if (!m_server.waitForFinished(3000))
        m_server.kill();
}
