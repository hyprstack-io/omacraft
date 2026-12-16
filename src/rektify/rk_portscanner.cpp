#include "rk_portscanner.h"

#include "rk_idsengine.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <algorithm>
#include <memory>

#include "rk_catalog.h"
#include "rk_netparse.h"

namespace {

// Ports that answer on most kinds of device, to tell which addresses are in use.
const QVector<int> kDiscoveryPorts{22, 53, 80, 135, 139, 443, 445, 515, 631, 3389, 5000, 8080, 8443, 9100, 62078};
const QVector<int> kHttpPorts{80, 81, 3000, 5000, 5173, 8000, 8008, 8080, 8081, 8088, 8888, 9000, 9090};

QString sanitize(const QByteArray &bytes) {
    QString out;
    for (char c : bytes.left(200)) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u == '\r' || u == '\n')
            break;
        if (u >= 0x20 && u < 0x7f)
            out += QChar(u);
    }
    return out.trimmed().left(120);
}

// NSE output is free text from the device; keep it printable and short.
QString scriptText(const QString &text) {
    QString out;
    for (const QChar c : text.left(900)) {
        if (c == '\n' || c == '\t' || (c.unicode() >= 0x20 && c.unicode() != 0x7f))
            out += c;
    }
    return out.trimmed();
}

// The nmap presets. Every one uses TCP connect scans (-sT): no raw packets,
// so no administrator rights. Scripts are from nmap's "safe" set, plus
// "version" scripts (part of -sV) and one named exception: ssl-enum-ciphers,
// "intrusive" only for its many handshakes. nmapPresetScriptsAreSafe checks
// this against the installed script.db.
struct Preset {
    const char *id, *label, *detail;
    QStringList args;
    bool oneHost;
    int minutes;
    const char *group;
};
const QVector<Preset> &presetTable() {
    static const QVector<Preset> table{
        // -- What's there ----------------------------------------------
        {"discover", "Find devices", "Lists every device that answers, with its name. Fast; no ports.",
         {"-sn", "-T4"}, false, 5, "Discover"},
        {"watch", "New-device watch", "Compares the devices on your network with the ones you accepted last time.",
         {"-sn", "-T4"}, false, 5, "Discover"},
        {"quick", "Quick check", "The 100 most common ports on each device. A minute or two for a home network.",
         {"-sT", "-T4", "-F", "--open"}, false, 15, "Discover"},
        {"services", "Services and versions", "The 1000 most common ports, and what software answers on each.",
         {"-sT", "-sV", "-T4", "--top-ports", "1000", "--open"}, false, 20, "Discover"},
        {"full", "Every TCP port", "All 65535 TCP ports on one address. Finds services hidden on unusual ports.",
         {"-sT", "-T4", "-Pn", "--open", "-p-"}, true, 30, "Discover"},
        // -- Security audits -------------------------------------------
        {"weak", "Weak and risky services",
         "Telnet, FTP with anonymous login, open SOCKS proxies, SMB without signing, RDP, VNC, databases and missing web security headers.",
         {"-sT", "-sV", "-T4", "--open", "-p",
          "21,22,23,25,80,110,135,139,143,445,1080,1433,1883,3306,3389,5432,5900,6379,8080,8888,9200,11211,27017",
          "--script", "ftp-anon,telnet-encryption,ssh2-enum-algos,smb2-security-mode,smb-security-mode,rdp-enum-encryption,"
                      "vnc-info,socks-auth-info,http-security-headers,http-cors"},
         false, 20, "Audit"},
        {"tls", "TLS and certificates",
         "Certificates (self-signed, expired, or a key known to be public), weak TLS versions or ciphers, and weak Diffie-Hellman groups on encrypted ports. Listing ciphers makes many connections to each port.",
         {"-sT", "-T4", "--open", "-p", "443,465,636,853,993,995,5986,8443,9443", "--script",
          "ssl-cert,ssl-enum-ciphers,ssl-dh-params,ssl-known-key"},
         false, 20, "Audit"},
        {"vuln", "Known vulnerabilities", "nmap's safe vulnerability scripts against the 200 most common ports. Never exploits anything.",
         {"-sT", "-sV", "-T4", "--open", "--top-ports", "200", "--script", "vuln and safe"}, false, 30, "Audit"},
        // -- One kind of device or service -----------------------------
        {"router", "Your router",
         "The router's admin pages, remote management (TR-069 on 7547), SSH or Telnet left on, and its DNS server. Pick \"Your router\" as the target.",
         {"-sT", "-sV", "-T4", "--open", "-p", "22,23,53,80,443,5000,7547,8080,8443,8291,49152", "--script",
          "http-title,http-server-header,ssh-hostkey,dns-nsid,banner"},
         false, 10, "Devices"},
        {"web", "Web servers and dashboards",
         "Every web server on the usual and dev ports: titles, server software, allowed methods, security headers, and exposed .git folders.",
         {"-sT", "-sV", "-T4", "--open", "-p", "80,443,3000,5000,5173,8000,8008,8080,8081,8443,8888,9000,9090,9443", "--script",
          "http-title,http-headers,http-methods,http-server-header,http-robots.txt,http-generator,http-git,http-security-headers"},
         false, 20, "Devices"},
        {"files", "File sharing",
         "SMB, FTP, NFS and rsync: anonymous FTP, old SMB versions, NFS exports anyone can mount.",
         {"-sT", "-sV", "-T4", "--open", "-p", "21,111,139,445,873,2049", "--script",
          "ftp-anon,ftp-syst,smb-protocols,smb2-capabilities,smb-os-discovery,nfs-showmount,rpcinfo"},
         false, 15, "Devices"},
        {"remote", "Remote access",
         "SSH, Telnet, RDP, VNC and WinRM: which are reachable, old SSH protocol 1, weak SSH algorithms and RDP encryption.",
         {"-sT", "-sV", "-T4", "--open", "-p", "22,23,2222,3389,5900,5901,5985,5986", "--script",
          "ssh-hostkey,ssh2-enum-algos,sshv1,rdp-enum-encryption,vnc-info,telnet-encryption"},
         false, 15, "Devices"},
        {"iot", "Cameras, printers and smart devices",
         "RTSP camera streams, MQTT brokers that let anyone read, printer ports and device web pages.",
         {"-sT", "-sV", "-T4", "--open", "-p", "23,80,443,515,554,631,1883,8000,8080,8554,8883,9100", "--script",
          "rtsp-methods,mqtt-subscribe,http-title,banner"},
         false, 15, "Devices"},
        {"databases", "Databases and caches",
         "MySQL, PostgreSQL, SQL Server, MongoDB, Redis, Memcached and Elasticsearch that answer without a password.",
         {"-sT", "-sV", "-T4", "--open", "-p", "1433,3306,5432,5984,6379,9042,9200,11211,27017", "--script",
          "mysql-info,redis-info,mongodb-info,ms-sql-info,memcached-info"},
         false, 15, "Devices"},
        {"mail", "Mail servers",
         "SMTP, POP3 and IMAP: what they offer, and their certificates.",
         {"-sT", "-sV", "-T4", "--open", "-p", "25,110,143,465,587,993,995", "--script",
          "smtp-commands,pop3-capabilities,imap-capabilities,ssl-cert"},
         false, 15, "Devices"},
    };
    return table;
}

const Preset *findPreset(const QString &id) {
    for (const auto &p : presetTable())
        if (id == QLatin1String(p.id))
            return &p;
    return nullptr;
}

QString httpBanner(const QByteArray &bytes) {
    const QString text = QString::fromLatin1(bytes.left(2048));
    const QString status = sanitize(bytes);
    static const QRegularExpression server(R"(\r?\nServer:\s*([^\r\n]+))", QRegularExpression::CaseInsensitiveOption);
    const auto m = server.match(text);
    return m.hasMatch() ? status + " · " + sanitize(m.captured(1).toLatin1()) : status;
}

}  // namespace

PortScanner::PortScanner(QObject *parent) : QObject(parent) {
    m_nmap.setProcessChannelMode(QProcess::SeparateChannels);
    connect(&m_nmap, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_running)
            return;
        const QByteArray xml = m_nmap.readAllStandardOutput();
        if (status != QProcess::NormalExit || code != 0) {
            fail("nmap stopped: " + sanitize(m_nmap.readAllStandardError()));
            return;
        }
        mergeNmap(xml);
        m_running = false;
        m_phase = m_lastPreset.isEmpty() ? "Done (nmap)" : "Done: " + QString(findPreset(m_lastPreset)->label);
        if (m_lastPreset == "watch")
            finishWatch();
        emit progressChanged();
        emit changed();
        emit findingsChanged();
    });
    connect(&m_nmap, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            fail("nmap isn't installed.");
    });
}

PortScanner::~PortScanner() {
    stop();
    // A QProcess that dies with its owner waits for the process and emits finished
    // from its own destructor, after this object is half gone. Unhook first.
    disconnect(&m_nmap, nullptr, this, nullptr);
}

bool PortScanner::nmapInstalled() const {
    return !QStandardPaths::findExecutable("nmap").isEmpty();
}

QStringList PortScanner::selfAddresses() const {
    QStringList out;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack))
            continue;
        if (iface.name().startsWith("veth"))
            continue;
        for (const auto &e : iface.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol)
                out << e.ip().toString();
    }
    return out;
}

QStringList PortScanner::localNetworks() const {
    QStringList out;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        const QString n = iface.name();
        if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack))
            continue;
        // Container bridges are this computer's own plumbing.
        if (n.startsWith("veth") || n.startsWith("docker") || n.startsWith("br-") || n.startsWith("virbr") || n.startsWith("podman"))
            continue;
        for (const auto &e : iface.addressEntries()) {
            if (e.ip().protocol() != QAbstractSocket::IPv4Protocol || !Net::isPrivateAddress(e.ip().toString()))
                continue;
            const int prefix = std::max(24, e.prefixLength());
            const quint32 base = e.ip().toIPv4Address() & (~0u << (32 - prefix));
            const QString cidr = QString("%1/%2").arg(QHostAddress(base).toString()).arg(prefix);
            if (!out.contains(cidr))
                out << cidr;
        }
    }
    return out;
}

PortScanner::Host &PortScanner::host(const QString &address) {
    for (auto &h : m_hosts)
        if (h.address == address)
            return h;
    Host h;
    h.address = address;
    h.self = m_selfAddresses.contains(address);
    m_hosts << h;
    return m_hosts.last();
}

void PortScanner::fail(const QString &message) {
    m_error = message;
    m_running = false;
    m_phase.clear();
    emit progressChanged();
    emit changed();
}

void PortScanner::scan(const QString &target, const QString &ports) {
    if (m_running)
        return;
    m_error.clear();
    m_hosts.clear();
    m_queue.clear();
    m_discovering.clear();
    m_lastPreset.clear();
    m_watch.clear();
    ++m_generation;
    m_selfAddresses.clear();
    for (const auto &a : selfAddresses())
        m_selfAddresses.insert(a);

    QStringList targets;
    QString error;
    if (target == "self") {
        targets = selfAddresses();
        if (targets.isEmpty())
            targets << "127.0.0.1";
    } else if (target == "gateway") {
        targets << gatewayAddress();
        targets.removeAll(QString());
        if (targets.isEmpty())
            error = "No router: this computer has no default route right now.";
    } else if (target == "lan") {
        for (const auto &net : localNetworks())
            targets += Net::expandTargets(net, &error);
        if (targets.isEmpty())
            error = "This computer isn't on a private network right now.";
    } else {
        targets = Net::expandTargets(target, &error);
    }
    if (!error.isEmpty() && targets.isEmpty()) {
        fail(error);
        return;
    }
    if (ports == "common")
        m_ports = Net::commonPorts();
    else if (ports == "wellknown") {
        m_ports.clear();
        for (int p = 1; p <= 1024; ++p)
            m_ports << p;
    } else if (ports == "all") {
        if (targets.size() > 1) {
            fail("Scan every port on one address at a time; for a network, use the common ports.");
            return;
        }
        m_ports.clear();
        for (int p = 1; p <= 65535; ++p)
            m_ports << p;
    } else {
        m_ports = Net::parsePortList(ports, &error);
        if (!error.isEmpty()) {
            fail(error);
            return;
        }
    }

    m_lastTarget = target == "self" ? "this computer" : target == "lan" ? localNetworks().join(", ")
                 : target == "gateway" ? "your router (" + targets.value(0) + ")" : target;
    m_running = true;
    m_done = 0;
    const bool local = target == "self";
    m_timeoutMs = local ? 300 : 700;

    if (targets.size() == 1) {
        host(targets.first()).up = true;
        for (int p : m_ports)
            m_queue << Job{targets.first(), p, false};
        m_phase = "Scanning " + targets.first();
    } else {
        // Hosts this computer already talked to are up; probe the rest.
        QFile arp("/proc/net/arp");
        QSet<QString> known;
        if (arp.open(QIODevice::ReadOnly))
            for (const auto &line : QString::fromLatin1(arp.readAll()).split('\n').mid(1)) {
                const QStringList f = line.split(' ', Qt::SkipEmptyParts);
                if (f.size() >= 4 && f[2] == "0x2" && f[3] != "00:00:00:00:00:00")
                    known.insert(f[0]);
            }
        for (const auto &t : targets) {
            if (known.contains(t) || m_selfAddresses.contains(t))
                host(t).up = true;
            else
                for (int p : kDiscoveryPorts)
                    m_queue << Job{t, p, true};
        }
        m_discovering = targets;
        m_phase = QString("Looking for devices on %1").arg(m_lastTarget);
        m_timeoutMs = 500;
    }
    m_total = m_queue.size();
    emit changed();
    emit progressChanged();
    if (m_queue.isEmpty())
        finishPhase();
    else
        startJobs();
}

void PortScanner::startJobs() {
    const int limit = m_timeoutMs <= 300 ? 256 : 128;
    while (m_running && m_inFlight < limit && !m_queue.isEmpty())
        launch(m_queue.takeFirst());
}

void PortScanner::launch(const Job &job) {
    ++m_inFlight;
    auto *socket = new QTcpSocket(this);
    auto done = std::make_shared<bool>(false);
    const int generation = m_generation;
    QPointer<QTcpSocket> guard(socket);
    auto finish = [this, job, done, generation, guard](bool open, bool alive, const QString &banner) {
        if (*done)
            return;
        *done = true;
        if (guard) {
            guard->abort();
            guard->deleteLater();
        }
        if (generation == m_generation)
            jobDone(job, open, alive, banner);
    };
    auto connected = std::make_shared<bool>(false);
    auto buffer = std::make_shared<QByteArray>();
    auto banner = [job, buffer] { return kHttpPorts.contains(job.port) ? httpBanner(*buffer) : sanitize(*buffer); };
    connect(socket, &QTcpSocket::connected, this, [this, socket, job, finish, connected, buffer, banner] {
        *connected = true;
        if (job.discovery) {
            finish(true, true, {});
            return;
        }
        // Give the service a moment to say who it is; ask web servers.
        if (kHttpPorts.contains(job.port))
            socket->write(QString("HEAD / HTTP/1.0\r\nHost: %1\r\nUser-Agent: REKTify-scan\r\n\r\n").arg(job.host).toLatin1());
        connect(socket, &QTcpSocket::readyRead, this, [socket, buffer] { *buffer += socket->readAll(); });
        QTimer::singleShot(job.port == 443 || job.port == 8443 ? 50 : 700, this, [finish, banner] { finish(true, true, banner()); });
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [finish, connected, banner](QAbstractSocket::SocketError e) {
        // The service hanging up after it spoke still means the port is open;
        // a refused connection still means something is at that address.
        if (*connected)
            finish(true, true, banner());
        else
            finish(false, e == QAbstractSocket::ConnectionRefusedError, {});
    });
    QTimer::singleShot(m_timeoutMs, this, [finish, connected] {
        if (!*connected)
            finish(false, false, {});
    });
    socket->connectToHost(job.host, quint16(job.port));
}

void PortScanner::jobDone(const Job &job, bool open, bool alive, const QString &banner) {
    --m_inFlight;
    ++m_done;
    if (alive || open) {
        Host &h = host(job.host);
        h.up = true;
        if (open && !job.discovery) {
            const Net::Service svc = Net::service(job.port, "tcp");
            Port p;
            p.port = job.port;
            p.service = svc.name;
            p.label = svc.label.isEmpty() ? QString("port %1").arg(job.port) : svc.label;
            p.exposure = svc.exposure.isEmpty() ? "medium" : svc.exposure;
            p.plaintext = svc.plaintext;
            p.banner = banner;
            h.ports << p;
            std::sort(h.ports.begin(), h.ports.end(), [](const Port &a, const Port &b) { return a.port < b.port; });
            emit changed();
        }
    }
    if (m_done % 32 == 0 || m_queue.isEmpty())
        emit progressChanged();
    if (!m_queue.isEmpty())
        startJobs();
    else if (m_inFlight == 0)
        finishPhase();
}

void PortScanner::finishPhase() {
    if (!m_discovering.isEmpty()) {
        // Discovery done: scan the ports on every device that answered.
        m_discovering.clear();
        for (const auto &h : m_hosts)
            if (h.up)
                for (int p : m_ports)
                    m_queue << Job{h.address, p, false};
        m_total = m_queue.size();
        m_done = 0;
        m_timeoutMs = 700;
        int up = 0;
        for (const auto &h : m_hosts)
            up += h.up;
        m_phase = QString("Scanning %1 device%2").arg(up).arg(up == 1 ? "" : "s");
        emit changed();
        emit progressChanged();
        if (!m_queue.isEmpty()) {
            startJobs();
            return;
        }
    }
    m_running = false;
    m_phase = "Done";
    // Names, where the network's DNS knows them.
    for (const auto &h : m_hosts) {
        if (!h.up)
            continue;
        const QString address = h.address;
        const int generation = m_generation;
        QHostInfo::lookupHost(address, this, [this, address, generation](const QHostInfo &info) {
            if (generation != m_generation || info.error() != QHostInfo::NoError || info.hostName() == address)
                return;
            host(address).name = info.hostName();
            emit changed();
        });
    }
    m_hosts.erase(std::remove_if(m_hosts.begin(), m_hosts.end(), [](const Host &h) { return !h.up; }), m_hosts.end());
    emit progressChanged();
    emit changed();
    emit findingsChanged();
}

void PortScanner::stop() {
    if (!m_running)
        return;
    ++m_generation;
    m_queue.clear();
    m_inFlight = 0;
    if (m_nmap.state() != QProcess::NotRunning) {
        m_nmap.kill();
        m_nmap.waitForFinished(1000);
    }
    m_running = false;
    m_phase = "Stopped";
    emit progressChanged();
    emit changed();
}

QString PortScanner::gatewayAddress() {
    QFile route("/proc/net/route");
    return route.open(QIODevice::ReadOnly) ? IdsEngine::defaultGateway(QString::fromUtf8(route.readAll())) : QString();
}

bool PortScanner::isTarget(const QString &target) {
    return target == "self" || target == "lan" || target == "gateway";
}

void PortScanner::scanWithNmap(const QString &target) {
    runPreset("services", target);
}

bool PortScanner::resolveTargets(const QString &target, QStringList *targets) {
    QString error;
    if (target == "self") {
        *targets = selfAddresses();
    } else if (target == "gateway") {
        const QString gw = gatewayAddress();
        if (gw.isEmpty()) {
            fail("No router: this computer has no default route right now.");
            return false;
        }
        *targets = {gw};
    } else if (target == "lan") {
        *targets = localNetworks();
    } else {
        Net::expandTargets(target, &error);  // validates the range; nmap gets the spec itself
        if (!error.isEmpty()) {
            fail(error);
            return false;
        }
        *targets << target.trimmed();
    }
    if (targets->isEmpty()) {
        fail(target == "lan" ? "This computer isn't on a private network right now." : "Nothing to scan.");
        return false;
    }
    return true;
}

QStringList PortScanner::presetArgs(const QString &preset, bool oneHost, QString *error) {
    const Preset *p = findPreset(preset);
    if (!p) {
        *error = "Unknown scan: " + preset;
        return {};
    }
    if (p->oneHost && !oneHost) {
        *error = QString("\"%1\" scans one address at a time; pick a single address.").arg(p->label);
        return {};
    }
    QStringList args = p->args;
    // One address that may drop pings: skip discovery and scan it anyway.
    if (oneHost && !args.contains("-sn") && !args.contains("-Pn"))
        args << "-Pn";
    return args;
}

QVariantList PortScanner::presets() const {
    QVariantList out;
    for (const auto &p : presetTable())
        out << QVariantMap{{"id", p.id}, {"label", p.label}, {"detail", p.detail}, {"oneHost", p.oneHost}, {"group", p.group},
                           {"command", "nmap " + p.args.join(' ')}};
    return out;
}

void PortScanner::runPreset(const QString &preset, const QString &target) {
    if (m_running)
        return;
    if (!nmapInstalled()) {
        fail("nmap isn't installed.");
        return;
    }
    QStringList targets;
    if (!resolveTargets(target, &targets))
        return;
    const bool oneHost = targets.size() == 1 && !targets.first().contains('/');
    QString error;
    const QStringList args = presetArgs(preset, oneHost, &error);
    if (args.isEmpty()) {
        fail(error);
        return;
    }
    const Preset *p = findPreset(preset);
    m_error.clear();
    m_hosts.clear();
    m_watch.clear();
    ++m_generation;
    m_selfAddresses.clear();
    for (const auto &a : selfAddresses())
        m_selfAddresses.insert(a);
    m_lastPreset = preset;
    m_lastTarget = target == "self" ? "this computer" : target == "gateway" ? "your router (" + targets.value(0) + ")" : targets.join(", ");
    m_running = true;
    m_total = 0;
    m_phase = QString("nmap: %1…").arg(QString(p->label).toLower());
    m_nmap.start("nmap", args + QStringList{"-oX", "-"} + targets);
    const int minutes = p->minutes;
    QTimer::singleShot(minutes * 60 * 1000, this, [this, gen = m_generation, minutes] {
        if (gen == m_generation && m_nmap.state() != QProcess::NotRunning) {
            m_nmap.kill();
            fail(QString("nmap took longer than %1 minutes and was stopped.").arg(minutes));
        }
    });
    emit changed();
    emit progressChanged();
}

void PortScanner::mergeNmap(const QByteArray &xml) {
    for (const auto &h : parseNmapXml(xml)) {
        if (!h.up)
            continue;
        Host &mine = host(h.address);
        mine.up = true;
        if (mine.name.isEmpty())
            mine.name = h.name;
        if (mine.mac.isEmpty()) {
            mine.mac = h.mac;
            mine.vendor = h.vendor;
        }
        mine.scripts += h.scripts;
        for (const auto &p : h.ports) {
            auto it = std::find_if(mine.ports.begin(), mine.ports.end(), [&](const Port &x) { return x.port == p.port && x.proto == p.proto; });
            if (it == mine.ports.end()) {
                mine.ports << p;
            } else {
                it->product = p.product;
                it->scripts = p.scripts;
            }
        }
    }
}

QString PortScanner::baselinePath() const {
    if (!m_baselinePath.isEmpty())
        return m_baselinePath;
    return QDir::homePath() + "/.local/state/rektify/lan-baseline.json";
}

QVariantMap PortScanner::compareWatch(const QVariantMap &baseline, const QVector<Host> &now) {
    QHash<QString, QVariantMap> before;
    for (const auto &v : baseline.value("devices").toList()) {
        const QVariantMap d = v.toMap();
        before.insert(d.value("address").toString(), d);
    }
    QVariantList added, gone;
    QSet<QString> seen;
    for (const auto &h : now) {
        seen.insert(h.address);
        if (!before.contains(h.address))
            added << QVariantMap{{"address", h.address}, {"name", h.name}, {"vendor", h.vendor}};
    }
    for (auto it = before.begin(); it != before.end(); ++it)
        if (!seen.contains(it.key()))
            gone << it.value();
    auto byAddress = [](const QVariant &a, const QVariant &b) {
        return QHostAddress(a.toMap().value("address").toString()).toIPv4Address()
               < QHostAddress(b.toMap().value("address").toString()).toIPv4Address();
    };
    std::sort(added.begin(), added.end(), byAddress);
    std::sort(gone.begin(), gone.end(), byAddress);
    return {{"recorded", !baseline.isEmpty()}, {"baselineAt", baseline.value("recordedAt")},
            {"baselineCount", before.size()}, {"added", added}, {"gone", gone}};
}

void PortScanner::finishWatch() {
    QFile file(baselinePath());
    QVariantMap baseline;
    if (file.open(QIODevice::ReadOnly))
        baseline = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
    m_watch = compareWatch(baseline, m_hosts);
    // First run: nothing to compare with, so this becomes the baseline.
    if (baseline.isEmpty())
        acceptBaseline();
}

void PortScanner::acceptBaseline() {
    if (m_lastPreset != "watch" || m_running)
        return;
    QJsonArray devices;
    for (const auto &h : m_hosts)
        devices.append(QJsonObject{{"address", h.address}, {"name", h.name}, {"vendor", h.vendor}});
    const QString when = QDateTime::currentDateTime().toString(Qt::ISODate);
    const QString path = baselinePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(QJsonObject{{"recordedAt", when}, {"network", m_lastTarget}, {"devices", devices}}).toJson()) < 0
        || !file.commit()) {
        m_error = "Couldn't save the baseline: " + file.errorString();
        emit changed();
        return;
    }
    m_watch = QVariantMap{{"recorded", true}, {"baselineAt", when}, {"baselineCount", int(m_hosts.size())},
                          {"added", QVariantList{}}, {"gone", QVariantList{}}, {"justRecorded", true}};
    emit changed();
}

QVector<PortScanner::Host> PortScanner::parseNmapXml(const QByteArray &xml) {
    QVector<Host> out;
    QXmlStreamReader r(xml);
    Host current;
    Port port;
    bool inHost = false, inPort = false;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto name = r.name();
            const auto a = r.attributes();
            if (name == u"host") {
                current = Host{};
                inHost = true;
            } else if (inHost && name == u"status") {
                current.up = a.value("state") == u"up";
            } else if (inHost && name == u"address" && (a.value("addrtype") == u"ipv4" || a.value("addrtype") == u"ipv6")) {
                current.address = a.value("addr").toString();
            } else if (inHost && name == u"address" && a.value("addrtype") == u"mac") {
                current.mac = a.value("addr").toString().toLower();
                current.vendor = a.value("vendor").toString();
            } else if (inHost && name == u"script") {
                const QVariantMap s{{"id", a.value("id").toString()}, {"output", scriptText(a.value("output").toString())}};
                if (inPort)
                    port.scripts << s;
                else
                    current.scripts << s;
            } else if (inHost && name == u"hostname" && current.name.isEmpty()) {
                current.name = a.value("name").toString();
            } else if (inHost && name == u"port") {
                port = Port{};
                port.port = a.value("portid").toInt();
                port.proto = a.value("protocol").toString();
                inPort = true;
            } else if (inPort && name == u"state") {
                if (a.value("state") != u"open")
                    port.port = 0;
            } else if (inPort && name == u"service") {
                port.service = a.value("name").toString();
                port.product = (a.value("product").toString() + " " + a.value("version").toString()).trimmed();
            }
        } else if (r.isEndElement()) {
            if (r.name() == u"port" && inPort) {
                inPort = false;
                if (port.port > 0) {
                    const Net::Service svc = Net::service(port.port, port.proto);
                    port.label = svc.label.isEmpty() ? (port.service.isEmpty() ? QString("port %1").arg(port.port) : port.service) : svc.label;
                    port.exposure = svc.exposure.isEmpty() ? "medium" : svc.exposure;
                    port.plaintext = svc.plaintext;
                    current.ports << port;
                }
            } else if (r.name() == u"host" && inHost) {
                inHost = false;
                if (!current.address.isEmpty())
                    out << current;
            }
        }
    }
    return out;
}

QVariantList PortScanner::hosts() const {
    QVariantList out;
    QVector<Host> sorted = m_hosts;
    std::sort(sorted.begin(), sorted.end(), [](const Host &a, const Host &b) {
        if (a.self != b.self)
            return a.self;
        return QHostAddress(a.address).toIPv4Address() < QHostAddress(b.address).toIPv4Address();
    });
    for (const auto &h : sorted) {
        QVariantList ports;
        QString worst = "info";
        for (const auto &p : h.ports) {
            ports << QVariantMap{{"port", p.port}, {"proto", p.proto}, {"label", p.label}, {"exposure", p.exposure},
                                 {"banner", p.banner}, {"product", p.product}, {"plaintext", p.plaintext},
                                 {"scripts", p.scripts}};
            if (Catalog::severityRank(p.exposure) < Catalog::severityRank(worst))
                worst = p.exposure;
        }
        out << QVariantMap{{"address", h.address}, {"name", h.name}, {"self", h.self}, {"ports", ports},
                           {"mac", h.mac}, {"vendor", h.vendor}, {"scripts", h.scripts},
                           {"worst", h.ports.isEmpty() ? QString() : worst}};
    }
    return out;
}

QVector<HubItem> PortScanner::findings() const {
    QVector<HubItem> out;
    for (const auto &h : m_hosts) {
        if (h.self)
            continue;  // this computer's own listeners come from the Network view
        QStringList risky, evidence;
        QString worst = "info";
        for (const auto &p : h.ports) {
            const bool bad = p.exposure == "critical" || p.exposure == "high" || p.plaintext;
            if (!bad)
                continue;
            risky << p.label;
            evidence << QString("%1/%2  %3%4").arg(p.port).arg(p.proto, p.label,
                                                       p.product.isEmpty() && p.banner.isEmpty() ? QString() : "  " + (p.product.isEmpty() ? p.banner : p.product));
            if (Catalog::severityRank(p.exposure) < Catalog::severityRank(worst))
                worst = p.exposure;
        }
        if (risky.isEmpty())
            continue;
        HubItem i;
        i.key = "network:lan:" + h.address;
        i.source = "network";
        i.category = "Your network";
        const QString who = h.name.isEmpty() ? h.address : QString("%1 (%2)").arg(h.name, h.address);
        i.title = QString("%1 offers %2").arg(who, risky.mid(0, 3).join(", ") + (risky.size() > 3 ? QString(" and %1 more").arg(risky.size() - 3) : QString()));
        i.severity = worst == "info" ? "medium" : worst;
        i.summary = QString("%1 risky service%2 open to your network").arg(risky.size()).arg(risky.size() == 1 ? "" : "s");
        i.description = QString("A device on your network answers on ports that are often left open by accident.");
        i.rationale = "Anything on the same network, including a compromised phone or smart TV, can reach these services. "
                      "Unencrypted ones (Telnet, FTP, HTTP) also expose passwords to anyone listening.";
        i.evidence = evidence.join('\n');
        i.remediation = {"If it's yours, turn the service off in the device's settings, or update its firmware.",
                         "Put smart-home and guest devices on a separate network (most routers call it a guest or IoT network).",
                         "If you don't recognise the device, look it up in your router's list of connected devices."};
        out << i;
    }
    return out;
}
