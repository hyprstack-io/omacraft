#include "rk_privacy.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpSocket>

#include "rk_backend.h"

namespace {

QString readText(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

bool validHost(const QString &host) {
    static const QRegularExpression name(R"(^[A-Za-z0-9]([A-Za-z0-9-]{0,62}\.)*[A-Za-z0-9-]{1,63}$)");
    return !QHostAddress(host).isNull() || name.match(host).hasMatch();
}

}  // namespace

Privacy::Privacy(Backend *backend, const QString &home, QObject *parent)
    : QObject(parent), m_backend(backend), m_home(home.isEmpty() ? QDir::homePath() : home) {
    connect(&m_check, &QProcess::finished, this, [this](int code) {
        const QJsonObject o = QJsonDocument::fromJson(m_check.readAllStandardOutput()).object();
        if (code == 0 && o.contains("IsTor"))
            m_torCheck = {{"isTor", o.value("IsTor").toBool()}, {"ip", o.value("IP").toString()}, {"error", QString()}};
        else
            m_torCheck = {{"isTor", false}, {"ip", QString()},
                          {"error", code == 7 || code == 97 ? "Nothing answered on 127.0.0.1:9050: Tor isn't running."
                                    : code == 28 ? "Tor didn't build a circuit in time. Try again in a minute."
                                                 : QString("The check failed (curl exit %1).").arg(code)}};
        emit torCheckChanged();
    });
    connect(&m_check, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_torCheck = {{"isTor", false}, {"ip", QString()}, {"error", "curl is missing."}};
        emit torCheckChanged();
    });
    if (m_backend)
        connect(m_backend, &Backend::operationFinished, this, [this](const QString &kind, bool) {
            if (kind.startsWith("task-tor") || kind == "task-mac-random" || kind == "task-undo" || kind.startsWith("install-"))
                refresh();
        });
    refresh();
}

Privacy::~Privacy() {
    m_check.disconnect(this);
    if (m_check.state() != QProcess::NotRunning) {
        m_check.kill();
        m_check.waitForFinished(500);
    }
}

QString Privacy::proxychainsPath() const { return m_home + "/.proxychains/proxychains.conf"; }

bool Privacy::proxychainsInstalled() const { return QFile::exists(proxychainsPath()); }

QString Privacy::proxychainsConfig(const QVariantMap &options) {
    const QString chain = options.value("chain", "strict").toString();
    const bool proxyDns = options.value("proxyDns", true).toBool();
    const QString host = options.value("host", "127.0.0.1").toString();
    bool ok = false;
    const int port = options.value("port", 9050).toInt(&ok);
    if ((chain != "strict" && chain != "dynamic") || !validHost(host) || !ok || port < 1 || port > 65535)
        return {};
    QStringList out{
        "# proxychains4 settings written by OmaCraft (REKTify → Network → Privacy).",
        "# Use: proxychains4 COMMAND   e.g. proxychains4 curl https://check.torproject.org/api/ip",
        "",
        chain == "strict" ? "# Every proxy below must answer, or the connection fails: never a silent fallback."
                          : "# Proxies that don't answer are skipped; at least one must work.",
        chain + "_chain",
        "",
    };
    if (proxyDns)
        out << "# Names are resolved by the proxy (Tor), so your DNS server never sees them."
            << "proxy_dns"
            << "remote_dns_subnet 224"
            << "";
    out << "tcp_read_time_out 15000"
        << "tcp_connect_time_out 8000"
        << ""
        << "[ProxyList]"
        << QString("socks5 %1 %2").arg(host).arg(port);
    return out.join('\n') + '\n';
}

QString Privacy::installProxychains(const QString &content) {
    const QString error = writeProxychains(content);
    setMessage(error.isEmpty() ? "Saved " + proxychainsPath() + ". proxychains4 reads it before /etc/proxychains.conf." : error);
    return error;
}

QString Privacy::writeProxychains(const QString &content) {
    // Accept only what proxychainsConfig writes: comments and known lines.
    static const QRegularExpression allowed(
        R"(^(#.*|strict_chain|dynamic_chain|proxy_dns|remote_dns_subnet 224|tcp_read_time_out \d{1,6}|tcp_connect_time_out \d{1,6}|\[ProxyList\]|socks5 \S+ \d{1,5})?$)");
    int proxies = 0;
    for (const auto &line : content.split('\n')) {
        if (!allowed.match(line).hasMatch())
            return "That isn't a configuration REKTify made: " + line.left(60);
        if (line.startsWith("socks5 "))
            ++proxies;
    }
    if (proxies != 1 || !content.contains("[ProxyList]"))
        return "The configuration needs exactly one proxy.";
    const QString path = proxychainsPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (QFile::exists(path)) {
        QFile::remove(path + ".bak");
        if (!QFile::copy(path, path + ".bak"))
            return "Couldn't keep a copy of the old " + path + "; nothing was changed.";
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(content.toUtf8()) < 0 || !f.commit())
        return "Couldn't write " + path + ": " + f.errorString();
    return {};
}

void Privacy::refresh() {
    auto has = [](const char *exe) { return !QStandardPaths::findExecutable(exe).isEmpty(); };
    m_tools = {{"tor", has("tor")}, {"torsocks", has("torsocks")}, {"proxychains", has("proxychains4")},
               {"nyx", has("nyx")}, {"torbrowser", has("torbrowser-launcher")}, {"curl", has("curl")}};
    m_torConfigured = QFile::exists("/etc/tor/torrc.d/50-rektify.conf");
    {
        QProcess p;
        p.start("systemctl", {"is-active", "tor.service"});
        m_torActive = p.waitForFinished(1500) && p.readAllStandardOutput().trimmed() == "active";
    }
    {
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, 9050);
        m_socksOpen = s.waitForConnected(300);
        s.abort();
    }
    // REKTify's NetworkManager drop-in, or iwd's setting.
    m_macMode = "off";
    const QString nm = readText("/etc/NetworkManager/conf.d/50-rektify-mac.conf");
    static const QRegularExpression cloned(R"(wifi\.cloned-mac-address=(\w+))");
    if (const auto m = cloned.match(nm); m.hasMatch())
        m_macMode = m.captured(1) == "permanent" ? "off" : m.captured(1);
    else if (readText("/etc/iwd/main.conf").contains(QRegularExpression(R"(AddressRandomization\s*=\s*network)")))
        m_macMode = "stable";
    m_nameservers.clear();
    QString resolv = readText("/run/systemd/resolve/resolv.conf");
    if (resolv.isEmpty())
        resolv = readText("/etc/resolv.conf");
    for (const auto &line : resolv.split('\n'))
        if (line.trimmed().startsWith("nameserver"))
            m_nameservers << line.trimmed().mid(10).trimmed();
    emit changed();
}

void Privacy::setMessage(const QString &text) {
    m_message = text;
    emit changed();
}

void Privacy::installTool(const QString &name) {
    if (m_backend)
        m_backend->installTool(name);
}

void Privacy::enableTor() {
    if (m_backend)
        m_backend->systemTask("tor-enable", "client");
}

void Privacy::disableTor() {
    if (m_backend)
        m_backend->systemTask("tor-disable", {});
}

void Privacy::undoTor() {
    if (m_backend)
        m_backend->systemTask("undo", "tor");
}

void Privacy::setMac(const QString &mode) {
    if (m_backend)
        m_backend->systemTask("mac-random", mode);
}

void Privacy::undoMac() {
    if (m_backend)
        m_backend->systemTask("undo", "mac");
}

void Privacy::verifyTor() {
    if (checking())
        return;
    m_torCheck = {};
    emit torCheckChanged();
    // socks5h: the name is resolved by Tor too. The Tor Project's own check.
    m_check.start("curl", {"--silent", "--max-time", "30", "--socks5-hostname", "127.0.0.1:9050",
                           "https://check.torproject.org/api/ip"});
    emit torCheckChanged();
}

void Privacy::openTorBrowser() {
    if (!QProcess::startDetached("torbrowser-launcher", {}))
        setMessage("torbrowser-launcher isn't installed.");
}
