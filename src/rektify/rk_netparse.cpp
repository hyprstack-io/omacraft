// Copied from REKTify (src/netparse.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_netparse.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

namespace Net {

// -- Services ----------------------------------------------------------------

namespace {

struct ServiceRow {
    int port;
    const char *proto;  // tcp, udp, or "" for both
    const char *name;
    const char *label;
    bool plaintext;
    const char *exposure;
};

// Exposure is how bad it is for this to answer from the network, assuming
// nobody meant it to.
const ServiceRow kServices[] = {
    {20, "tcp", "ftp-data", "FTP data", true, "high"},
    {21, "tcp", "ftp", "FTP", true, "high"},
    {22, "tcp", "ssh", "SSH", false, "medium"},
    {23, "tcp", "telnet", "Telnet", true, "critical"},
    {25, "tcp", "smtp", "SMTP mail", true, "medium"},
    {53, "", "dns", "DNS", true, "medium"},
    {67, "udp", "dhcp", "DHCP server", false, "medium"},
    {68, "udp", "dhcp-client", "DHCP client", false, "info"},
    {69, "udp", "tftp", "TFTP", true, "high"},
    {80, "tcp", "http", "HTTP", true, "medium"},
    {88, "", "kerberos", "Kerberos", false, "medium"},
    {110, "tcp", "pop3", "POP3 mail", true, "medium"},
    {111, "", "rpcbind", "RPC portmapper", false, "high"},
    {123, "udp", "ntp", "NTP time", false, "low"},
    {135, "tcp", "msrpc", "Windows RPC", false, "high"},
    {137, "udp", "netbios-ns", "NetBIOS name service", true, "high"},
    {138, "udp", "netbios-dgm", "NetBIOS datagrams", true, "high"},
    {139, "tcp", "netbios-ssn", "NetBIOS/SMB", true, "high"},
    {143, "tcp", "imap", "IMAP mail", true, "medium"},
    {161, "udp", "snmp", "SNMP", true, "high"},
    {389, "", "ldap", "LDAP", true, "high"},
    {443, "tcp", "https", "HTTPS", false, "low"},
    {443, "udp", "quic", "QUIC/HTTP3", false, "low"},
    {445, "tcp", "smb", "SMB file sharing", false, "high"},
    {465, "tcp", "smtps", "SMTP over TLS", false, "low"},
    {500, "udp", "ike", "IPsec IKE", false, "low"},
    {514, "udp", "syslog", "Syslog", true, "medium"},
    {546, "udp", "dhcpv6-client", "DHCPv6 client", false, "info"},
    {548, "tcp", "afp", "Apple file sharing", false, "high"},
    {554, "tcp", "rtsp", "RTSP video", true, "medium"},
    {587, "tcp", "submission", "Mail submission", false, "low"},
    {631, "", "ipp", "Printing (CUPS)", true, "medium"},
    {636, "tcp", "ldaps", "LDAP over TLS", false, "medium"},
    {853, "", "dns-over-tls", "DNS over TLS", false, "low"},
    {873, "tcp", "rsync", "rsync daemon", true, "high"},
    {993, "tcp", "imaps", "IMAP over TLS", false, "low"},
    {995, "tcp", "pop3s", "POP3 over TLS", false, "low"},
    {1080, "tcp", "socks", "SOCKS proxy", false, "high"},
    {1194, "udp", "openvpn", "OpenVPN", false, "low"},
    {1433, "tcp", "mssql", "Microsoft SQL Server", false, "high"},
    {1514, "tcp", "wazuh-agent", "Wazuh agent events", false, "medium"},
    {1515, "tcp", "wazuh-enroll", "Wazuh enrollment", false, "medium"},
    {1521, "tcp", "oracle", "Oracle database", false, "high"},
    {1714, "", "kdeconnect", "KDE Connect", false, "low"},
    {1883, "tcp", "mqtt", "MQTT", true, "high"},
    {1900, "udp", "ssdp", "UPnP discovery", true, "medium"},
    {2049, "", "nfs", "NFS", false, "high"},
    {2375, "tcp", "docker", "Docker API (no TLS)", true, "critical"},
    {2376, "tcp", "docker-tls", "Docker API (TLS)", false, "high"},
    {3000, "tcp", "dev-3000", "Dev server (3000)", true, "medium"},
    {3306, "tcp", "mysql", "MySQL/MariaDB", false, "high"},
    {3389, "tcp", "rdp", "Remote Desktop", false, "high"},
    {3478, "udp", "stun", "STUN/TURN", false, "low"},
    {4369, "tcp", "epmd", "Erlang port mapper", false, "high"},
    {5000, "tcp", "dev-5000", "Dev server / UPnP (5000)", true, "medium"},
    {5037, "tcp", "adb", "Android debug bridge", false, "high"},
    {5173, "tcp", "vite", "Vite dev server", true, "medium"},
    {5353, "udp", "mdns", "mDNS (Avahi)", true, "low"},
    {5355, "", "llmnr", "LLMNR", true, "medium"},
    {5432, "tcp", "postgresql", "PostgreSQL", false, "high"},
    {5601, "tcp", "kibana", "Kibana/OpenSearch Dashboards", false, "high"},
    {5672, "tcp", "amqp", "RabbitMQ", false, "high"},
    {5900, "tcp", "vnc", "VNC remote desktop", true, "high"},
    {5901, "tcp", "vnc-1", "VNC remote desktop (:1)", true, "high"},
    {6000, "tcp", "x11", "X11 display", true, "critical"},
    {6379, "tcp", "redis", "Redis", true, "critical"},
    {6443, "tcp", "kubernetes", "Kubernetes API", false, "high"},
    {6881, "", "bittorrent", "BitTorrent", false, "low"},
    {8000, "tcp", "http-8000", "HTTP (8000)", true, "medium"},
    {8080, "tcp", "http-alt", "HTTP (8080)", true, "medium"},
    {8443, "tcp", "https-alt", "HTTPS (8443)", false, "low"},
    {8888, "tcp", "http-8888", "HTTP/Jupyter (8888)", true, "high"},
    {9000, "tcp", "http-9000", "HTTP/PHP-FPM (9000)", true, "medium"},
    {9090, "tcp", "http-9090", "Prometheus/Cockpit (9090)", true, "medium"},
    {9100, "tcp", "jetdirect", "Printer raw/node exporter", true, "medium"},
    {9200, "tcp", "elasticsearch", "Elasticsearch/OpenSearch", false, "critical"},
    {9300, "tcp", "elasticsearch-cluster", "Elasticsearch cluster", false, "high"},
    {11211, "", "memcached", "memcached", true, "critical"},
    {27017, "tcp", "mongodb", "MongoDB", false, "critical"},
    {51820, "udp", "wireguard", "WireGuard", false, "low"},
    {55000, "tcp", "wazuh-api", "Wazuh API", false, "high"},
};

bool portsMatch(const QString &spec, int port) {
    if (spec.isEmpty())
        return true;
    for (const auto &part : spec.split(',', Qt::SkipEmptyParts)) {
        const QStringList range = part.trimmed().split(QRegularExpression("[-:]"));
        bool ok1 = false, ok2 = true;
        const int lo = range.value(0).toInt(&ok1);
        const int hi = range.size() > 1 ? range.value(1).toInt(&ok2) : lo;
        if (ok1 && ok2 && port >= lo && port <= hi)
            return true;
    }
    return false;
}

}  // namespace

Service service(int port, const QString &proto) {
    for (const auto &row : kServices) {
        if (row.port != port)
            continue;
        const QString p = QString::fromLatin1(row.proto);
        if (!p.isEmpty() && !proto.isEmpty() && p != proto)
            continue;
        return {QString::fromLatin1(row.name), QString::fromLatin1(row.label), row.plaintext,
                QString::fromLatin1(row.exposure)};
    }
    return {};
}

QVector<int> commonPorts() {
    QVector<int> out;
    for (const auto &row : kServices)
        if (!out.contains(row.port) && QString::fromLatin1(row.proto) != "udp")
            out << row.port;
    for (int extra : {81, 1025, 2000, 2222, 3001, 4000, 4443, 5001, 7000, 7070, 8001, 8008, 8081, 8088, 8181, 9001, 9443, 10000})
        if (!out.contains(extra))
            out << extra;
    std::sort(out.begin(), out.end());
    return out;
}

// -- Sockets -----------------------------------------------------------------

namespace {

void splitAddress(const QString &token, QString *addr, QString *iface, int *port) {
    const qsizetype colon = token.lastIndexOf(':');
    QString host = colon < 0 ? token : token.left(colon);
    const QString portText = colon < 0 ? QString() : token.mid(colon + 1);
    *port = portText == "*" ? 0 : portText.toInt();
    iface->clear();
    if (host.startsWith('[')) {
        const qsizetype close = host.indexOf(']');
        const QString rest = host.mid(close + 1);
        if (rest.startsWith('%'))
            *iface = rest.mid(1);
        host = host.mid(1, close - 1);
    } else if (host.contains('%')) {
        *iface = host.section('%', 1);
        host = host.section('%', 0, 0);
    }
    *addr = host;
}

}  // namespace

bool Socket::listening() const {
    return state == "LISTEN" || (proto == "udp" && state == "UNCONN");
}

bool Socket::loopbackOnly() const {
    return localIface == "lo" || local.startsWith("127.") || local == "::1";
}

bool Socket::containerOnly() const {
    return localIface.startsWith("docker") || localIface.startsWith("br-") || localIface.startsWith("virbr")
           || localIface.startsWith("podman") || localIface.startsWith("cni");
}

bool Socket::allInterfaces() const {
    return localIface.isEmpty() && (local == "0.0.0.0" || local == "::" || local == "*");
}

QVector<Socket> parseSockets(const QString &text) {
    static const QRegularExpression ws("\\s+");
    static const QRegularExpression user(R"re(\(\("([^"]+)",pid=(\d+))re");
    QVector<Socket> out;
    for (const auto &line : text.split('\n')) {
        const QStringList f = line.trimmed().split(ws, Qt::SkipEmptyParts);
        if (f.size() < 6 || (f[0] != "tcp" && f[0] != "udp"))
            continue;
        Socket s;
        s.proto = f[0];
        s.state = f[1];
        splitAddress(f[4], &s.local, &s.localIface, &s.localPort);
        QString peerIface;
        splitAddress(f[5], &s.peer, &peerIface, &s.peerPort);
        const auto m = user.match(line);
        if (m.hasMatch()) {
            s.process = m.captured(1);
            s.pid = m.captured(2).toInt();
        }
        out << s;
    }
    return out;
}

// -- Kernel counters -----------------------------------------------------------

QHash<QString, qint64> parseSnmp(const QString &text) {
    QHash<QString, qint64> out;
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    for (qsizetype i = 0; i + 1 < lines.size(); i += 2) {
        const QStringList names = lines[i].split(' ', Qt::SkipEmptyParts);
        const QStringList values = lines[i + 1].split(' ', Qt::SkipEmptyParts);
        if (names.isEmpty() || values.isEmpty() || names[0] != values[0])
            continue;
        const QString group = names[0].chopped(1);  // "Tcp:" -> "Tcp"
        for (qsizetype j = 1; j < names.size() && j < values.size(); ++j)
            out.insert(group + "." + names[j], values[j].toLongLong());
    }
    return out;
}

QVector<InterfaceCounters> parseNetDev(const QString &text) {
    QVector<InterfaceCounters> out;
    for (const auto &line : text.split('\n')) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0 || line.contains('|'))
            continue;
        const QStringList v = line.mid(colon + 1).split(' ', Qt::SkipEmptyParts);
        if (v.size() < 10)
            continue;
        InterfaceCounters c;
        c.name = line.left(colon).trimmed();
        c.rxBytes = v[0].toLongLong();
        c.rxPackets = v[1].toLongLong();
        c.txBytes = v[8].toLongLong();
        c.txPackets = v[9].toLongLong();
        out << c;
    }
    return out;
}

// -- Packets -------------------------------------------------------------------

QVariantMap Packet::toMap() const {
    return {{"time", time}, {"iface", iface}, {"direction", direction}, {"family", family},
            {"proto", proto}, {"src", src}, {"dst", dst}, {"sport", sport}, {"dport", dport},
            {"length", length}, {"info", info}, {"plaintext", plaintext}};
}

namespace {

// "192.168.1.5.443" / "2600::1.443" / "192.168.1.5" -> host and port.
void splitHostPort(const QString &token, bool v6, QString *host, int *port) {
    *port = -1;
    *host = token;
    const qsizetype dot = token.lastIndexOf('.');
    if (dot < 0)
        return;
    bool numeric = false;
    const int p = token.mid(dot + 1).toInt(&numeric);
    if (!numeric)
        return;
    if (v6 || token.count('.') == 4) {
        *host = token.left(dot);
        *port = p;
    }
}

QString classify(const QString &transport, int a, int b) {
    auto either = [&](int p) { return a == p || b == p; };
    if (either(53)) return "DNS";
    if (either(5353)) return "mDNS";
    if (either(5355)) return "LLMNR";
    if (either(853)) return "DoT";
    if (either(67) || either(68) || either(546) || either(547)) return "DHCP";
    if (either(123)) return "NTP";
    if (transport == "TCP") {
        if (either(80) || either(8080) || either(8000)) return "HTTP";
        if (either(443) || either(8443)) return "TLS";
        if (either(21) || either(20)) return "FTP";
        if (either(22)) return "SSH";
        if (either(23)) return "Telnet";
        if (either(25) || either(587)) return "SMTP";
        if (either(110)) return "POP3";
        if (either(143)) return "IMAP";
        if (either(993) || either(995) || either(465)) return "TLS";
    } else if (transport == "UDP") {
        if (either(443)) return "QUIC";
        if (either(1900)) return "SSDP";
        if (either(51820)) return "WireGuard";
    }
    return transport;
}

}  // namespace

bool parsePacket(const QString &line, Packet *out) {
    QStringList t = line.split(' ', Qt::SkipEmptyParts);
    if (t.size() < 3)
        return false;
    bool ok = false;
    Packet p;
    p.time = t[0].toDouble(&ok);
    if (!ok)
        return false;
    int i = 1;
    static const QStringList directions{"In", "Out", "M", "B", "P"};
    if (t.size() > 3 && directions.contains(t[2])) {
        p.iface = t[1];
        p.direction = t[2] == "In" ? "In" : t[2] == "Out" ? "Out" : QString();
        i = 3;
    }
    const QString family = t.value(i);
    static const QRegularExpression lengthRe(R"(length (\d+))");
    if (family.startsWith("ARP")) {
        p.family = "ARP";
        p.proto = "ARP";
        p.info = t.mid(i + 1).join(' ');
        const auto m = lengthRe.match(p.info);
        p.length = m.hasMatch() ? m.captured(1).toInt() : 0;
        *out = p;
        return true;
    }
    if (family != "IP" && family != "IP6")
        return false;
    p.family = family;
    const bool v6 = family == "IP6";
    if (t.size() < i + 4 || t[i + 2] != ">")
        return false;
    splitHostPort(t[i + 1], v6, &p.src, &p.sport);
    QString dst = t[i + 3];
    if (dst.endsWith(':'))
        dst.chop(1);
    splitHostPort(dst, v6, &p.dst, &p.dport);
    p.info = t.mid(i + 4).join(' ');

    QString transport;
    if (p.info.startsWith("Flags ["))
        transport = "TCP";
    else if (p.info.startsWith("ICMP6"))
        transport = "ICMPv6";
    else if (p.info.startsWith("ICMP"))
        transport = "ICMP";
    else if (p.info.startsWith("UDP") || p.info.startsWith("BOOTP") || p.info.startsWith("NTP"))
        transport = "UDP";
    else if (p.sport >= 0)
        transport = (p.sport == 53 || p.dport == 53 || p.sport == 5353 || p.dport == 5353) ? "UDP" : "TCP";
    else
        transport = family;
    p.proto = p.sport >= 0 ? classify(transport, p.sport, p.dport) : transport;

    // tcpdump ends most summaries with "length N"; DNS ones end with "(N)".
    const auto m = lengthRe.match(p.info);
    if (m.hasMatch()) {
        p.length = m.captured(1).toInt();
    } else {
        static const QRegularExpression tail(R"(\((\d+)\)$)");
        const auto n = tail.match(p.info);
        p.length = n.hasMatch() ? n.captured(1).toInt() : 0;
    }
    static const QStringList plain{"HTTP", "FTP", "Telnet", "DNS", "POP3", "IMAP", "SMTP", "LLMNR"};
    p.plaintext = plain.contains(p.proto);
    *out = p;
    return true;
}

QStringList capturePresets() {
    return {"all", "tcp", "udp", "dns", "http", "tls", "ftp", "icmp", "arp", "plaintext"};
}

// -- Firewall ------------------------------------------------------------------

QVariantMap FwRule::toMap() const {
    return {{"backend", backend}, {"family", family}, {"table", table}, {"chain", chain},
            {"action", action}, {"direction", direction}, {"proto", proto}, {"ports", ports},
            {"source", source}, {"iface", iface}, {"comment", comment}, {"text", text}};
}

QString FirewallReport::manager() const {
    if (ufw.active)
        return "ufw";
    for (const auto &z : zones)
        if (z.active)
            return "firewalld";
    if (services.value("firewalld") == "active")
        return "firewalld";
    for (const auto &c : chains)
        if (c.backend == "nftables" && c.hook == "input")
            return "nftables";
    for (const auto &c : chains)
        if (c.backend.startsWith("ip") && c.name == "INPUT" && (c.policy == "DROP" || c.rules > 0))
            return "iptables";
    return {};
}

namespace {

QString nftValue(const QJsonValue &v) {
    if (v.isDouble())
        return QString::number(v.toInteger());
    if (v.isString())
        return v.toString();
    if (v.isArray()) {
        QStringList parts;
        for (const auto &x : v.toArray())
            parts << nftValue(x);
        return parts.join(", ");
    }
    const auto o = v.toObject();
    if (o.contains("set")) {
        QStringList parts;
        for (const auto &x : o.value("set").toArray())
            parts << nftValue(x);
        return "{ " + parts.join(", ") + " }";
    }
    if (o.contains("range")) {
        const auto r = o.value("range").toArray();
        return nftValue(r.at(0)) + "-" + nftValue(r.at(1));
    }
    if (o.contains("prefix")) {
        const auto p = o.value("prefix").toObject();
        return nftValue(p.value("addr")) + "/" + QString::number(p.value("len").toInt());
    }
    if (o.contains("payload")) {
        const auto p = o.value("payload").toObject();
        return p.value("protocol").toString() + " " + p.value("field").toString();
    }
    if (o.contains("meta"))
        return o.value("meta").toObject().value("key").toString();
    if (o.contains("ct"))
        return "ct " + o.value("ct").toObject().value("key").toString();
    return "…";
}

void nftRuleFields(const QJsonArray &exprs, FwRule *rule) {
    QStringList text;
    for (const auto &e : exprs) {
        const auto o = e.toObject();
        if (o.contains("match")) {
            const auto m = o.value("match").toObject();
            const QString left = nftValue(m.value("left"));
            const QString right = nftValue(m.value("right"));
            const QString op = m.value("op").toString();
            text << left + (op == "==" || op == "in" ? " " : " " + op + " ") + right;
            const QString cleanRight = QString(right).remove("{ ").remove(" }").remove(' ');
            if (left == "tcp dport" || left == "udp dport" || left == "th dport") {
                rule->proto = left.startsWith("th") ? QString() : left.left(3);
                rule->ports = cleanRight;
            } else if (left == "ip saddr" || left == "ip6 saddr") {
                rule->source = cleanRight;
            } else if (left == "iifname" || left == "iif") {
                rule->iface = right;
            } else if (left == "meta l4proto" || left == "ip protocol" || left == "ip6 nexthdr") {
                rule->proto = cleanRight;
            }
        } else if (o.contains("accept")) {
            rule->action = "accept";
            text << "accept";
        } else if (o.contains("drop")) {
            rule->action = "drop";
            text << "drop";
        } else if (o.contains("reject")) {
            rule->action = "reject";
            text << "reject";
        } else if (o.contains("return")) {
            rule->action = "return";
            text << "return";
        } else if (o.contains("jump") || o.contains("goto")) {
            const QString kind = o.contains("jump") ? "jump" : "goto";
            rule->action = "jump";
            text << kind + " " + o.value(kind).toObject().value("target").toString();
        } else if (o.contains("limit")) {
            const auto l = o.value("limit").toObject();
            text << QString("limit rate %1/%2").arg(l.value("rate").toInt()).arg(l.value("per").toString());
        } else if (o.contains("log")) {
            if (rule->action.isEmpty())
                rule->action = "log";
            text << "log";
        } else if (o.contains("counter")) {
            text << "counter";
        } else if (o.contains("xt")) {
            text << "xt " + o.value("xt").toObject().value("name").toString();
        } else if (!o.isEmpty()) {
            text << o.keys().value(0);
        }
    }
    if (rule->action.isEmpty())
        rule->action = "other";
    rule->text = text.join(' ');
}

QString directionForChain(const QString &chain, const QString &hook) {
    const QString c = (hook.isEmpty() ? chain : hook).toLower();
    if (c.contains("input")) return "in";
    if (c.contains("output")) return "out";
    if (c.contains("forward")) return "forward";
    return {};
}

}  // namespace

void parseNftJson(const QByteArray &json, FirewallReport *report) {
    const auto items = QJsonDocument::fromJson(json).object().value("nftables").toArray();
    QHash<QString, int> chainIndex;
    for (const auto &item : items) {
        const auto o = item.toObject();
        if (o.contains("chain")) {
            const auto c = o.value("chain").toObject();
            FwChain chain;
            chain.backend = "nftables";
            chain.family = c.value("family").toString();
            chain.table = c.value("table").toString();
            chain.name = c.value("name").toString();
            chain.hook = c.value("hook").toString();
            chain.policy = c.value("policy").toString();
            chain.priority = c.value("prio").toInt();
            chainIndex.insert(chain.family + "/" + chain.table + "/" + chain.name, report->chains.size());
            report->chains << chain;
        } else if (o.contains("rule")) {
            const auto r = o.value("rule").toObject();
            FwRule rule;
            rule.backend = "nftables";
            rule.family = r.value("family").toString();
            rule.table = r.value("table").toString();
            rule.chain = r.value("chain").toString();
            rule.comment = r.value("comment").toString();
            nftRuleFields(r.value("expr").toArray(), &rule);
            const int ci = chainIndex.value(rule.family + "/" + rule.table + "/" + rule.chain, -1);
            if (ci >= 0) {
                ++report->chains[ci].rules;
                rule.direction = directionForChain(rule.chain, report->chains[ci].hook);
            } else {
                rule.direction = directionForChain(rule.chain, {});
            }
            report->rules << rule;
        }
    }
}

void parseIptablesSave(const QString &text, const QString &backend, FirewallReport *report) {
    QString table;
    static const QRegularExpression policy(R"(^:(\S+) (\S+))");
    static const QRegularExpression comment(R"re(--comment "?([^"]*?)"?(?: -|$))re");
    QHash<QString, int> chainIndex;
    for (const auto &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('*')) {
            table = line.mid(1);
        } else if (line.startsWith(':')) {
            const auto m = policy.match(line);
            if (!m.hasMatch())
                continue;
            FwChain c;
            c.backend = backend;
            c.family = backend == "ip6tables" ? "ip6" : "ip";
            c.table = table;
            c.name = m.captured(1);
            c.policy = m.captured(2) == "-" ? QString() : m.captured(2);
            c.hook = table == "filter" && QStringList{"INPUT", "OUTPUT", "FORWARD"}.contains(c.name) ? c.name.toLower() : QString();
            chainIndex.insert(table + "/" + c.name, report->chains.size());
            report->chains << c;
        } else if (line.startsWith("-A ")) {
            const QStringList t = line.split(' ', Qt::SkipEmptyParts);
            FwRule r;
            r.backend = backend;
            r.family = backend == "ip6tables" ? "ip6" : "ip";
            r.table = table;
            r.chain = t.value(1);
            r.text = line.mid(3 + r.chain.size()).trimmed();
            for (qsizetype i = 2; i < t.size(); ++i) {
                const QString &a = t[i];
                const QString next = t.value(i + 1);
                if (a == "-p") r.proto = next;
                else if (a == "--dport" || a == "--dports") r.ports = QString(next).replace(':', '-');
                else if (a == "-s") r.source = next;
                else if (a == "-i") r.iface = next;
                else if (a == "-j" || a == "-g") {
                    const QString target = next.toUpper();
                    r.action = target == "ACCEPT" ? "accept" : target == "DROP" ? "drop" : target == "REJECT" ? "reject"
                             : target == "RETURN" ? "return" : target == "LOG" ? "log" : "jump";
                }
            }
            const auto m = comment.match(line);
            if (m.hasMatch())
                r.comment = m.captured(1);
            if (r.action.isEmpty())
                r.action = "other";
            const int ci = chainIndex.value(table + "/" + r.chain, -1);
            if (ci >= 0)
                ++report->chains[ci].rules;
            r.direction = directionForChain(r.chain, {});
            report->rules << r;
        }
    }
}

UfwStatus parseUfwStatus(const QString &text) {
    UfwStatus s;
    static const QRegularExpression cols(R"(\s{2,})");
    static const QRegularExpression defaults(R"(Default: (\S+) \(incoming\), (\S+) \(outgoing\)(?:, (\S+) \(routed\))?)");
    bool inTable = false;
    for (const auto &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith("Status:")) {
            s.active = line.contains("active") && !line.contains("inactive");
        } else if (line.startsWith("Logging:")) {
            s.logging = line.mid(8).trimmed();
        } else if (line.startsWith("Default:")) {
            const auto m = defaults.match(line);
            if (m.hasMatch()) {
                s.defaultIn = m.captured(1);
                s.defaultOut = m.captured(2);
                s.defaultRouted = m.captured(3);
            }
        } else if (line.startsWith("--")) {
            inTable = true;
        } else if (inTable && !line.isEmpty()) {
            const QStringList c = line.split(cols, Qt::SkipEmptyParts);
            if (c.size() < 3)
                continue;
            FwRule r;
            r.backend = "ufw";
            r.text = line;
            QString to = c[0];
            const QString act = c[1].toUpper();
            QString from = c[2];
            const qsizetype hash = line.indexOf("# ");
            if (hash >= 0)
                r.comment = line.mid(hash + 2).trimmed();
            if (from.contains(" # "))
                from = from.section(" # ", 0, 0);
            r.family = to.contains("(v6)") || from.contains("(v6)") ? "ip6" : "ip";
            to.remove("(v6)");
            from.remove("(v6)");
            to = to.trimmed();
            from = from.trimmed();
            r.action = act.startsWith("ALLOW") ? "accept" : act.startsWith("DENY") ? "drop"
                     : act.startsWith("REJECT") ? "reject" : act.startsWith("LIMIT") ? "limit" : "other";
            r.direction = act.contains("OUT") ? "out" : act.contains("FWD") ? "forward" : "in";
            // "22/tcp", "1714:1764/udp", "80,443/tcp", "OpenSSH", "Anywhere on wg0"
            if (to.contains(" on ")) {
                r.iface = to.section(" on ", 1).trimmed();
                to = to.section(" on ", 0, 0).trimmed();
            }
            if (to.contains('/')) {
                r.ports = to.section('/', 0, 0).replace(':', '-');
                r.proto = to.section('/', 1);
            } else if (to != "Anywhere") {
                bool numeric = false;
                to.toInt(&numeric);
                if (numeric)
                    r.ports = to;
                else
                    r.ports = to;  // an app profile name; kept as text
            }
            r.source = from.startsWith("Anywhere") ? QString() : from;
            s.rules << r;
        }
    }
    return s;
}

QVector<FirewalldZone> parseFirewalldZones(const QString &text) {
    QVector<FirewalldZone> out;
    for (const auto &raw : text.split('\n')) {
        if (raw.trimmed().isEmpty())
            continue;
        if (!raw.startsWith(' ') && !raw.startsWith('\t')) {
            FirewalldZone z;
            z.name = raw.section(' ', 0, 0).trimmed();
            z.active = raw.contains("(active)");
            out << z;
            continue;
        }
        if (out.isEmpty())
            continue;
        auto &z = out.last();
        const QString line = raw.trimmed();
        const QString key = line.section(':', 0, 0).trimmed();
        const QString value = line.section(':', 1).trimmed();
        const QStringList list = value.split(' ', Qt::SkipEmptyParts);
        if (key == "target") z.target = value;
        else if (key == "interfaces") z.interfaces = list;
        else if (key == "sources") z.sources = list;
        else if (key == "services") z.services = list;
        else if (key == "ports") z.ports = list;
        else if (key == "rich rules") { /* rules follow on their own lines */ }
        else if (line.startsWith("rule ")) z.richRules << line;
    }
    return out;
}

DnsStatus parseResolvectl(const QString &text) {
    DnsStatus d;
    static const QRegularExpression dnssec(R"(DNSSEC=(\S+))");
    bool global = true;
    for (const auto &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith("Link "))
            global = false;
        if (line.startsWith("Protocols:")) {
            if (global) {
                d.dnsOverTls = line.contains("+DNSOverTLS");
                d.llmnr = line.contains("+LLMNR");
                d.mdns = line.contains("+mDNS");
            } else {
                d.dnsOverTls = d.dnsOverTls || line.contains("+DNSOverTLS");
            }
            const auto m = dnssec.match(line);
            if (m.hasMatch() && (global || d.dnssec.isEmpty()))
                d.dnssec = m.captured(1);
        } else if (line.startsWith("resolv.conf mode:")) {
            d.resolvConfMode = line.section(':', 1).trimmed();
        } else if (line.startsWith("Current DNS Server:") || line.startsWith("DNS Servers:")) {
            for (const auto &s : line.section(':', 1).split(' ', Qt::SkipEmptyParts))
                if (!d.servers.contains(s))
                    d.servers << s;
        }
    }
    return d;
}

FirewallReport parseFirewallSections(const QHash<QString, QString> &sections) {
    FirewallReport r;
    r.collected = sections.contains("services");
    for (const auto &line : sections.value("services").split('\n', Qt::SkipEmptyParts)) {
        const QString name = line.section(' ', 0, 0);
        r.services.insert(name, line.section(' ', 1).trimmed());
    }
    if (sections.contains("nft"))
        parseNftJson(sections.value("nft").toUtf8(), &r);
    // iptables-nft rules also show up in nft's ruleset as opaque "xt"
    // matches; the iptables view of them is the readable one.
    r.rules.erase(std::remove_if(r.rules.begin(), r.rules.end(),
                                 [](const FwRule &x) { return x.backend == "nftables" && x.text.contains("xt "); }),
                  r.rules.end());
    if (sections.contains("iptables"))
        parseIptablesSave(sections.value("iptables"), "iptables", &r);
    if (sections.contains("ip6tables"))
        parseIptablesSave(sections.value("ip6tables"), "ip6tables", &r);
    if (sections.contains("ufw"))
        r.ufw = parseUfwStatus(sections.value("ufw"));
    if (sections.contains("firewalld"))
        r.zones = parseFirewalldZones(sections.value("firewalld"));
    r.dns = parseResolvectl(sections.value("resolvectl"));
    for (const auto &line : sections.value("dnsmasq").split('\n', Qt::SkipEmptyParts))
        if (!line.startsWith('#'))
            r.dns.dnsmasqConfig << line.trimmed();
    r.dns.dnsmasq = r.services.value("dnsmasq") == "active";
    for (auto it = sections.begin(); it != sections.end(); ++it)
        r.raw.insert(it.key(), it.value());
    return r;
}

QString inboundVerdict(const FirewallReport &report, const QString &proto, int port) {
    if (!report.collected)
        return "unknown";
    const QString manager = report.manager();
    auto protoMatches = [&](const QString &p) { return p.isEmpty() || p == proto; };
    if (manager == "ufw") {
        for (const auto &r : report.ufw.rules) {
            if (r.direction != "in" || !protoMatches(r.proto))
                continue;
            bool numeric = true;
            for (const QChar c : r.ports)
                numeric = numeric && (c.isDigit() || c == ',' || c == '-');
            if (!numeric)
                continue;  // app profile; can't tell its ports
            if (!portsMatch(r.ports, port))
                continue;
            if (r.action == "accept" || r.action == "limit")
                return "allowed";
            if (r.action == "drop" || r.action == "reject")
                return "blocked";
        }
        return report.ufw.defaultIn == "allow" ? "allowed" : "blocked";
    }
    if (manager == "firewalld") {
        static const QHash<QString, int> known{{"ssh", 22}, {"http", 80}, {"https", 443}, {"mdns", 5353},
                                               {"dhcpv6-client", 546}, {"samba", 445}, {"cockpit", 9090},
                                               {"ipp", 631}, {"dns", 53}, {"kdeconnect", 1716}};
        for (const auto &z : report.zones) {
            if (!z.active)
                continue;
            if (z.target == "ACCEPT")
                return "allowed";
            for (const auto &s : z.services)
                if (known.value(s, -1) == port)
                    return "allowed";
            for (const auto &p : z.ports)
                if (p.section('/', 1) == proto && portsMatch(p.section('/', 0, 0), port))
                    return "allowed";
        }
        return "blocked";
    }
    if (manager == "nftables" || manager == "iptables") {
        // A drop or reject anywhere on the way in wins; an accept only
        // matters if every input chain would otherwise let it through.
        bool anyDropPolicy = false;
        bool accepted = false;
        for (const auto &c : report.chains) {
            const bool input = c.hook == "input";
            if (!input)
                continue;
            if (c.policy.compare("drop", Qt::CaseInsensitive) == 0)
                anyDropPolicy = true;
        }
        for (const auto &r : report.rules) {
            if (r.direction != "in" || !protoMatches(r.proto) || r.ports.isEmpty() || !portsMatch(r.ports, port))
                continue;
            if (r.action == "drop" || r.action == "reject")
                return "blocked";
            if (r.action == "accept" && r.source.isEmpty() && r.iface.isEmpty())
                accepted = true;
        }
        if (!anyDropPolicy)
            return "allowed";
        return accepted ? "allowed" : "blocked";
    }
    return "allowed";  // no firewall at all
}

// -- Addresses -------------------------------------------------------------------

bool isPrivateAddress(const QString &address) {
    QHostAddress a(address);
    if (a.isNull())
        return false;
    if (a.isLoopback() || a.isLinkLocal() || a.isPrivateUse())
        return true;
    bool ok = false;
    const quint32 v4 = a.toIPv4Address(&ok);
    return ok && (v4 & 0xFFC00000u) == 0x64400000u;  // 100.64.0.0/10 (CGNAT)
}

QStringList expandTargets(const QString &spec, QString *error) {
    QStringList out;
    const QString s = spec.trimmed();
    error->clear();
    if (s.isEmpty()) {
        *error = "Enter an address or a network, like 192.168.1.0/24.";
        return {};
    }
    if (s.contains('/')) {
        const auto subnet = QHostAddress::parseSubnet(s);
        if (subnet.first.isNull() || subnet.first.protocol() != QAbstractSocket::IPv4Protocol) {
            *error = "Networks have to be IPv4, like 192.168.1.0/24.";
            return {};
        }
        if (subnet.second < 22) {
            *error = "That network is too big to sweep; use /22 or smaller (1024 addresses).";
            return {};
        }
        if (!isPrivateAddress(subnet.first.toString())) {
            *error = "Only private networks (10.x, 172.16-31.x, 192.168.x, 100.64-127.x) can be scanned.";
            return {};
        }
        const quint32 base = subnet.first.toIPv4Address() & (subnet.second == 0 ? 0 : ~0u << (32 - subnet.second));
        const quint32 count = 1u << (32 - subnet.second);
        for (quint32 i = 0; i < count; ++i) {
            if (count > 2 && (i == 0 || i == count - 1))
                continue;  // network and broadcast addresses
            out << QHostAddress(base + i).toString();
        }
        return out;
    }
    QHostAddress a(s);
    if (a.isNull()) {
        *error = "Enter an IP address; host names aren't looked up, so a scan can't wander off this network.";
        return {};
    }
    if (!isPrivateAddress(a.toString())) {
        *error = "Only addresses on private networks, or this computer, can be scanned.";
        return {};
    }
    return {a.toString()};
}

QVector<int> parsePortList(const QString &spec, QString *error) {
    QVector<int> out;
    error->clear();
    static const QRegularExpression part(R"(^(\d{1,5})(?:-(\d{1,5}))?$)");
    for (const auto &raw : spec.split(',', Qt::SkipEmptyParts)) {
        const auto m = part.match(raw.trimmed());
        const int lo = m.captured(1).toInt();
        const int hi = m.captured(2).isEmpty() ? lo : m.captured(2).toInt();
        if (!m.hasMatch() || lo < 1 || hi > 65535 || hi < lo) {
            *error = QString("“%1” isn't a port or a range like 8000-8100.").arg(raw.trimmed());
            return {};
        }
        for (int p = lo; p <= hi; ++p)
            out << p;
    }
    if (out.isEmpty())
        *error = "Enter at least one port.";
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace Net
