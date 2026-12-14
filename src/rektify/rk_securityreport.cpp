// Copied from REKTify (src/securityreport.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_securityreport.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextDocument>
#include <QTimer>
#include <algorithm>

#include "rk_backend.h"
#include "rk_catalog.h"
#include "rk_filepicker.h"
#include "rk_hub.h"
#include "rk_netparse.h"
#include "rk_network.h"

namespace {

// The ports the report asks every device about, and the scripts it runs on
// them. Scripts are all in nmap's "safe" category: they read what a service
// offers and never try passwords or exploits.
const QString kReportPorts = "--top-ports";
const QString kReportScripts =
    "socks-auth-info,ftp-anon,telnet-encryption,smb2-security-mode,smb-security-mode,ssl-cert,http-server-header,http-cors,vnc-info";

QString sevLabel(const QString &s) {
    if (s == "lowmed")
        return "LOW–MED";
    return s.toUpper();
}

bool inSubnet(const QString &address, const QString &subnet) {
    QString error;
    return !subnet.isEmpty() && Net::expandTargets(subnet, &error).contains(address);
}

QString scriptOutput(const QVariantList &scripts, const QString &id) {
    for (const auto &v : scripts) {
        const auto m = v.toMap();
        if (m.value("id").toString() == id)
            return m.value("output").toString();
    }
    return {};
}

bool hasPort(const SecurityReport::Device &d, int port) {
    return std::any_of(d.ports.begin(), d.ports.end(), [port](const PortScanner::Port &p) { return p.port == port; });
}

const PortScanner::Port *findPort(const SecurityReport::Device &d, int port) {
    for (const auto &p : d.ports)
        if (p.port == port)
            return &p;
    return nullptr;
}

// What kind of thing a device probably is, from its vendor and its ports.
struct Kind {
    QString label;
    QString type;  // router, self, pc, phone, tv, iot, printer, server, unknown
};

Kind classify(const SecurityReport::Device &d, const QString &hostname) {
    const QString v = d.vendor.toLower();
    auto word = [&](const char *w) { return QRegularExpression(QString("\\b%1\\b").arg(w)).match(v).hasMatch(); };
    auto any = [&](std::initializer_list<int> ports) {
        return std::any_of(ports.begin(), ports.end(), [&](int p) { return hasPort(d, p); });
    };
    if (d.self)
        return {QString("This computer (%1)").arg(hostname), "self"};
    if (d.gateway)
        return {d.vendor.isEmpty() ? "Router / gateway" : "Router / gateway", "router"};
    if (any({8001, 8002, 9197, 1925, 7676}) || ((v.contains("samsung") || v.contains("lg elec") || v.contains("roku")
                                                    || v.contains("vizio") || v.contains("hisense") || v.contains("tcl"))
                                                   && any({7000, 8008, 8009, 8080, 9080})))
        return {"Smart TV", "tv"};
    if (v.contains("amazon"))
        return {"Amazon Echo / Fire TV", "iot"};
    if (word("ring"))
        return {"Ring doorbell / camera", "iot"};
    if (any({554}) || v.contains("hikvision") || v.contains("dahua") || v.contains("wyze") || v.contains("arlo"))
        return {"Camera", "iot"};
    if (any({62078}))
        return {"iPhone / iPad", "phone"};
    if (any({8008, 8009}) && (v.contains("google") || v.isEmpty()))
        return {"Chromecast / Google TV", "tv"};
    if (v.contains("google") || word("nest"))
        return {"Google / Nest device", "iot"};
    if (any({135, 139, 445, 3389}))
        return {"Windows PC", "pc"};
    if (any({631, 9100, 515}))
        return {"Printer", "printer"};
    if (v.contains("synology") || v.contains("qnap"))
        return {"NAS", "server"};
    if (v.contains("raspberry"))
        return {"Raspberry Pi", "server"};
    // Brands that only make smart-home gear.
    if (v.contains("tuya") || v.contains("shelly") || v.contains("sonos") || v.contains("philips") || v.contains("signify")
        || v.contains("ecobee") || v.contains("wiz ") || v.contains("lifx"))
        return {d.name.isEmpty() ? "Smart-home device" : d.name, "iot"};
    // Makers of Wi-Fi chips that end up in cheap, anonymous devices: the
    // vendor says nothing about what the device is.
    if (d.name.isEmpty() && (v.contains("espressif") || v.contains("gaoshengda") || v.contains("realtek") || v.contains("azurewave")
                             || v.contains("murata") || v.contains("mediatek") || v.contains("ampak") || v.contains("silicon labs")))
        return {"Unknown", "unknown"};
    if (v.contains("apple"))
        return {"Apple device", "phone"};
    if (any({22}))
        return {"Linux / server", "server"};
    if (!d.name.isEmpty())
        return {d.name, "unknown-named"};
    return {"Unknown", "unknown"};
}

QString shortAddress(const QString &address, const QString &subnet) {
    // ".254" when it's in the scanned /24, the whole address otherwise.
    const QString base = subnet.section('/', 0, 0);
    const int dot = base.lastIndexOf('.');
    if (dot > 0 && address.startsWith(base.left(dot + 1)) && address.count('.') == 3)
        return address.mid(dot);
    return address;
}

QString who(const SecurityReport::Device &d, const Kind &k, const QString &subnet) {
    QString label = k.label;
    if (k.type == "unknown")
        label = "Unknown device";
    return QString("%1 (%2)").arg(label, shortAddress(d.address, subnet));
}

struct Fix {
    QString key, title, body, code, callout, codeNote;
    int phase = 2;
    QStringList steps, bullets;
    bool biggest = false;
};

struct Finding {
    QString severity, title, device, meta, evidence, why, phrase;
    QStringList bullets;
    Fix fix;
    bool hasFix = false;
    bool fromChecklist = false;
    QString checklistKey;
};

QVariantMap fixToMap(const Fix &f) {
    return {{"key", f.key}, {"title", f.title}, {"body", f.body}, {"code", f.code}, {"callout", f.callout},
            {"codeNote", f.codeNote}, {"phase", f.phase}, {"steps", f.steps}, {"bullets", f.bullets}, {"biggest", f.biggest}};
}

}  // namespace

// -- Parsers ---------------------------------------------------------------------

QHash<QString, QString> SecurityReport::loadVendors(const QString &path) {
    QHash<QString, QString> out;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;
    while (!file.atEnd()) {
        const QByteArray line = file.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const int space = line.indexOf(' ');
        if (space <= 0)
            continue;
        out.insert(QString::fromLatin1(line.left(space)).toUpper(), QString::fromUtf8(line.mid(space + 1)).trimmed());
    }
    return out;
}

QString SecurityReport::vendorFor(const QString &mac, const QHash<QString, QString> &table) {
    QString hex = mac;
    hex.remove(':').remove('-');
    hex = hex.toUpper();
    if (hex.size() < 6)
        return {};
    // Locally administered (randomised) addresses have no vendor.
    bool ok = false;
    const int first = hex.left(2).toInt(&ok, 16);
    if (ok && (first & 0x02))
        return "Private (randomised) address";
    for (int len : {9, 7, 6}) {
        const auto it = table.constFind(hex.left(len));
        if (it != table.constEnd())
            return it.value();
    }
    return {};
}

QHash<QString, QString> SecurityReport::parseNeigh(const QByteArray &json) {
    QHash<QString, QString> out;
    for (const auto &v : QJsonDocument::fromJson(json).array()) {
        const auto o = v.toObject();
        const QString dst = o.value("dst").toString(), mac = o.value("lladdr").toString().toLower();
        if (dst.contains(':') || mac.isEmpty())
            continue;
        const auto states = o.value("state").toArray();
        if (!states.isEmpty() && states.first().toString() == "FAILED")
            continue;
        out.insert(dst, mac);
    }
    return out;
}

QPair<QString, QString> SecurityReport::parseNmcliWifi(const QString &text) {
    for (const QString &line : text.split('\n')) {
        // -t separates fields with ':' and escapes literal ones as "\:".
        QStringList fields;
        QString cur;
        for (int i = 0; i < line.size(); ++i) {
            if (line[i] == '\\' && i + 1 < line.size()) {
                cur += line[++i];
            } else if (line[i] == ':') {
                fields << cur;
                cur.clear();
            } else {
                cur += line[i];
            }
        }
        fields << cur;
        if (fields.size() >= 3 && fields[0] == "yes")
            return {fields[1], fields[2].trimmed()};
    }
    return {};
}

QString SecurityReport::portRanges(QVector<int> ports) {
    std::sort(ports.begin(), ports.end());
    ports.erase(std::unique(ports.begin(), ports.end()), ports.end());
    QStringList out;
    for (int i = 0; i < ports.size();) {
        int j = i;
        while (j + 1 < ports.size() && ports[j + 1] == ports[j] + 1)
            ++j;
        if (j - i >= 2)
            out << QString("%1–%2").arg(ports[i]).arg(ports[j]);
        else
            for (int k = i; k <= j; ++k)
                out << QString::number(ports[k]);
        i = j + 1;
    }
    return out.join(", ");
}

// -- The analysis ----------------------------------------------------------------

QVariantMap SecurityReport::analyze(const Facts &f) {
    QVector<Finding> findings;
    QVariantList good;
    auto addGood = [&](const QString &label, const QString &text) { good << QVariantMap{{"label", label}, {"text", text}}; };

    QHash<QString, Kind> kinds;
    for (const auto &d : f.devices)
        kinds.insert(d.address, classify(d, f.hostname));

    int iot = 0, computers = 0, unknown = 0;
    QStringList iotNames;
    QVector<const Device *> unknowns;
    for (const auto &d : f.devices) {
        const Kind &k = kinds[d.address];
        if (k.type == "iot" || k.type == "tv") {
            ++iot;
            iotNames << k.label;
        } else if (k.type == "pc" || k.type == "phone" || k.type == "server" || k.type == "self") {
            ++computers;
        } else if (k.type == "unknown") {
            ++unknown;
            unknowns << &d;
        }
    }

    // 1. Each device on the network.
    for (const auto &d : f.devices) {
        if (d.self)
            continue;
        const Kind &k = kinds[d.address];
        const QString dev = who(d, k, f.subnet);
        QString macPart = d.mac.isEmpty() ? QString() : " · MAC " + d.mac;

        // Proxies.
        if (const auto *p = findPort(d, 1080)) {
            const QString auth = scriptOutput(p->scripts, "socks-auth-info");
            const bool open = auth.contains("No authentication", Qt::CaseInsensitive);
            Finding x;
            x.severity = open ? "high" : "medium";
            x.title = open ? "Unauthenticated SOCKS proxy on port 1080" : "Proxy port 1080 is open";
            x.device = dev;
            x.meta = d.address + macPart + " · port 1080/tcp";
            x.evidence = open ? "Port 1080 accepts a SOCKS connection with no authentication. REKTify only asked which login "
                                "methods it offers; it never used the proxy to relay anything."
                              : "Port 1080, the usual SOCKS proxy port, is open." + (auth.isEmpty() ? QString() : " nmap: " + auth.left(160));
            x.why = "An open proxy on a home device is a classic sign of \"proxyware\": hidden apps that rent out your internet "
                    "connection to strangers, who then commit fraud, scraping or account attacks under your IP address. Some "
                    "vendors run legitimate services here too, so treat it as unexplained until you confirm.";
            x.phrase = QString("%1 proxy on %2").arg(open ? "an unauthenticated" : "an open", k.label);
            x.hasFix = true;
            x.fix = {"proxy-" + d.address, "Identify and contain the proxy device", {}, QString("nmap -Pn -p1080 %1").arg(d.address),
                     {}, "If it stays open and you can't explain it, unplug the device or move it to a guest network.", 1,
                     {QString("Find MAC %1 in your router's list of connected devices and in the device's own app.").arg(d.mac.isEmpty() ? d.address : d.mac),
                      "Update the device, and remove any VPN, \"earn money\", free-streaming or unknown apps from it.",
                      "If it's a streaming box or has sideloaded apps, factory-reset it.",
                      "Re-check from this computer. The goal is closed or filtered:"},
                     {}, false};
            findings << x;
        }

        // Cleartext logins.
        if (hasPort(d, 23)) {
            Finding x;
            x.severity = "high";
            x.title = "Telnet is open";
            x.device = dev;
            x.meta = d.address + macPart + " · port 23/tcp";
            x.evidence = "Telnet answers on port 23.";
            x.why = "Telnet sends passwords in the clear and is a favourite way in for botnets such as Mirai, which try default "
                    "passwords on every Telnet port they can reach.";
            x.phrase = "Telnet on " + k.label;
            x.hasFix = true;
            x.fix = {"telnet-" + d.address, "Turn off Telnet on " + dev, {}, QString("nmap -Pn -p23 %1").arg(d.address), {}, {}, 1,
                     {"Turn Telnet off in the device's settings or update its firmware.", "Change its admin password: anything that "
                      "offered Telnet may still have the factory one.", "Re-check:"}, {}, false};
            findings << x;
        }
        if (const auto *p = findPort(d, 21)) {
            const bool anon = scriptOutput(p->scripts, "ftp-anon").contains("Anonymous FTP login allowed", Qt::CaseInsensitive);
            Finding x;
            x.severity = anon ? "high" : "medium";
            x.title = anon ? "FTP allows anonymous logins" : "FTP is open";
            x.device = dev;
            x.meta = d.address + macPart + " · port 21/tcp" + (p->product.isEmpty() ? QString() : " · " + p->product);
            x.evidence = anon ? "The FTP server lets anyone log in as \"anonymous\"." : "An FTP server answers on port 21.";
            x.why = "FTP sends passwords and files unencrypted. An anonymous one lets anything on your network read, and "
                    "sometimes write, its files.";
            x.phrase = "FTP on " + k.label;
            x.hasFix = true;
            x.fix = {"ftp-" + d.address, "Close FTP on " + dev, {}, {}, {}, {}, 1,
                     {"Turn the FTP server off, or switch it to SFTP.", "If it must stay, turn off anonymous access."}, {}, false};
            findings << x;
        }

        // Databases and caches that should never be on the LAN.
        {
            QStringList dbs;
            QVector<int> dbPorts;
            for (const auto &p : d.ports)
                if (QList<int>{1433, 3306, 5432, 6379, 9200, 11211, 27017}.contains(p.port)) {
                    dbs << QString("%1 (%2)").arg(p.label).arg(p.port);
                    dbPorts << p.port;
                }
            if (!dbs.isEmpty()) {
                Finding x;
                x.severity = "high";
                x.title = "Database reachable from the network";
                x.device = dev;
                x.meta = d.address + " · " + dbs.join(", ");
                x.evidence = dbs.join(", ") + " answer" + (dbs.size() == 1 ? "s" : "") + " to anything on your network.";
                x.why = "Databases and caches are built to sit behind an application. Exposed ones are found and emptied (or "
                        "ransomed) within hours when they reach the internet, and on a LAN any compromised device can do the same.";
                x.phrase = "a database open on " + k.label;
                x.hasFix = true;
                x.fix = {"db-" + d.address, "Close the database ports on " + dev, {}, {}, {}, {}, 1,
                         {"Bind the service to 127.0.0.1, or allow only the machines that need it in its firewall.",
                          "Make sure it requires a password."}, {}, false};
                findings << x;
            }
        }

        // Windows file sharing.
        if (hasPort(d, 445) || hasPort(d, 139) || hasPort(d, 135)) {
            QVector<int> ps;
            for (int p : {135, 139, 445, 5357})
                if (hasPort(d, p))
                    ps << p;
            const QString smb2 = scriptOutput(d.scripts, "smb2-security-mode");
            const QString smb1 = scriptOutput(d.scripts, "smb-security-mode");
            const bool signingOff = smb2.contains("not required", Qt::CaseInsensitive) || smb1.contains("disabled", Qt::CaseInsensitive);
            const bool v1 = !smb1.isEmpty();
            Finding x;
            x.severity = v1 ? "high" : "medium";
            x.title = v1 ? "Windows file sharing with SMBv1 reachable from the LAN" : "Windows file sharing (SMB/RPC) reachable from the LAN";
            x.device = dev;
            x.meta = d.address + (d.name.isEmpty() ? QString() : " · " + d.name) + " · ports " + portRanges(ps);
            x.evidence = QString("Ports %1 are open.").arg(portRanges(ps))
                         + (signingOff ? " Message signing is not required." : QString())
                         + (v1 ? " The old SMBv1 protocol answers." : QString());
            x.why = "SMB is the main way ransomware and worms spread between Windows machines. A work laptop should also be "
                    "kept apart from your personal devices.";
            x.phrase = "a Windows PC with file sharing open";
            x.hasFix = true;
            x.fix = {"smb", "Isolate the Windows PC", {}, "Set-SmbServerConfiguration -RequireSecuritySignature $true\n"
                                                         "Disable-WindowsOptionalFeature -Online -FeatureName SMB1Protocol",
                     {}, "PowerShell, as administrator, on the Windows PC.", 2, {},
                     {"Work laptop: put it on the guest network so it's kept apart from your personal devices, in both directions.",
                      "Personal PC: set the Wi-Fi profile to Public (Settings → Network & Internet → Wi-Fi → network → Network "
                      "profile type). If you need file sharing, require SMB signing and remove SMBv1:"},
                     false};
            findings << x;
        }

        // Remote desktops.
        for (int port : {3389, 5900}) {
            if (const auto *p = findPort(d, port)) {
                const bool noAuth = port == 5900 && scriptOutput(p->scripts, "vnc-info").contains("None", Qt::CaseInsensitive);
                Finding x;
                x.severity = noAuth ? "critical" : "medium";
                x.title = port == 3389 ? "Remote Desktop (RDP) is open" : noAuth ? "VNC with no password" : "VNC remote desktop is open";
                x.device = dev;
                x.meta = QString("%1 · port %2/tcp").arg(d.address).arg(port);
                x.evidence = noAuth ? "VNC offers a session with no authentication at all." : QString("A remote-desktop service answers on port %1.").arg(port);
                x.why = "Remote desktops are brute-forced constantly, and a weak password or an unpatched server gives an "
                        "attacker the whole machine.";
                x.phrase = "a remote desktop open on " + k.label;
                x.hasFix = true;
                x.fix = {"rdp-" + d.address, "Lock down remote desktop on " + dev, {}, {}, {}, {}, noAuth ? 1 : 2,
                         {"Turn it off if nobody uses it.", "Otherwise require a strong password (and Network Level Authentication "
                          "for RDP), and allow it only from the computers that need it."}, {}, false};
                findings << x;
            }
        }

        // Routers: the admin page.
        if (d.gateway) {
            const auto *http = findPort(d, 80);
            const auto *https = findPort(d, 443);
            QStringList issues;
            QString server;
            for (const auto *p : {http, https})
                if (p && server.isEmpty()) {
                    server = scriptOutput(p->scripts, "http-server-header");
                    if (server.isEmpty())
                        server = p->product;
                }
            bool selfSigned = false;
            if (https) {
                const QString cert = scriptOutput(https->scripts, "ssl-cert");
                static const QRegularExpression subj("Subject:\\s*(.+)"), iss("Issuer:\\s*(.+)");
                const auto s = subj.match(cert), i = iss.match(cert);
                selfSigned = s.hasMatch() && i.hasMatch() && s.captured(1).trimmed() == i.captured(1).trimmed();
            }
            if (http)
                issues << "plain HTTP";
            if (selfSigned)
                issues << "self-signed TLS";
            if (!issues.isEmpty() || !server.isEmpty()) {
                QVector<int> ps;
                for (const auto &p : d.ports)
                    ps << p.port;
                Finding x;
                x.severity = http ? "medium" : "low";
                x.title = "Router admin page" + (server.isEmpty() ? QString() : " runs " + server.section(' ', 0, 1))
                          + (issues.isEmpty() ? QString() : ", " + issues.join(", "));
                x.device = dev;
                x.meta = d.address + (server.isEmpty() ? QString() : " · " + server) + " · ports " + portRanges(ps);
                x.evidence = QString("The admin page is served%1%2.").arg(http ? " over unencrypted HTTP" : "",
                                                                          selfSigned ? QString(http ? " and" : "") + " with a self-signed certificate" : "");
                x.why = "Consumer routers often run old web server software with known vulnerabilities. The admin page is only "
                        "reachable from inside your network, but that's exactly where a compromised smart device would be.";
                x.phrase = "a router admin page served over " + QString(http ? "plain HTTP" : "a self-signed certificate");
                x.hasFix = true;
                x.fix = {"router", "Lock down the router admin", {}, {}, {}, {}, 1,
                         {QString("Go to https://%1 and change the admin password from the sticker default to a unique 20+ character one.").arg(d.address),
                          "Delete any port forwards you don't recognise.",
                          "Turn on all firewall attack protections and leave every \"allow inbound\" option off.",
                          "Turn off UPnP unless a game console or app needs it.",
                          "Check that the firmware is current."}, {}, false};
                findings << x;
            }
            const bool remote = hasPort(d, 22) || hasPort(d, 23) || hasPort(d, 7547) || hasPort(d, 8080);
            // "only DNS and the admin page are open on the LAN"
            QStringList open;
            for (const auto &p : d.ports) {
                const QString what = QList<int>{80, 443, 8080, 8443}.contains(p.port) ? QString("the admin page")
                                     : p.port == 53                                  ? QString("DNS")
                                                                                     : p.label;
                if (!open.contains(what))
                    open << what;
            }
            const QString joined = open.size() <= 1 ? open.join("") : open.mid(0, open.size() - 1).join(", ") + " and " + open.last();
            if (!remote && d.ports.size() <= 3)
                addGood("Router", (d.ports.isEmpty() ? QString("nothing is open on the LAN")
                                                     : QString("only %1 %2 open on the LAN").arg(joined, open.size() == 1 ? "is" : "are"))
                                      + ". No telnet, SSH or remote-management ports.");
        }

        // Smart TVs and other chatty devices: attack surface.
        // (Not when the device already has a finding of its own: that one says enough.)
        const bool flagged = std::any_of(findings.begin(), findings.end(), [&](const Finding &x) { return x.device == dev; });
        if (!d.gateway && !flagged && (k.type == "tv" || k.type == "iot") && d.ports.size() >= 5) {
            QVector<int> ps;
            QStringList cors;
            for (const auto &p : d.ports) {
                ps << p.port;
                if (!scriptOutput(p.scripts, "http-cors").isEmpty())
                    cors << QString::number(p.port);
            }
            Finding x;
            x.severity = "medium";
            x.title = QString("%1 exposes %2 services%3").arg(k.type == "tv" ? "Smart TV" : k.label).arg(d.ports.size())
                          .arg(cors.isEmpty() ? QString() : ", " + QString(cors.size() == 1 ? "one" : "some") + " open to any web page");
            x.device = dev;
            x.meta = QString("%1 · %2 open services").arg(d.address).arg(d.ports.size());
            x.evidence = QString("Open ports: %1.").arg(portRanges(ps))
                         + (cors.isEmpty() ? QString()
                                           : QString(" Port %1 allows cross-origin requests, so any website open in a browser on "
                                                     "your network can send requests to it.").arg(cors.join(", ")));
            x.why = "Smart TVs and similar devices get few security updates and collect a lot of data. Every open service is "
                    "something a compromised device on your network can reach.";
            x.phrase = (k.type == "tv" ? QString("a smart TV") : "the " + k.label) + " with " + QString::number(d.ports.size()) + " open services";
            x.hasFix = true;
            x.fix = {"tv", "Smart TV and device privacy and updates",
                     "Update the firmware. Turn off viewing-information services and interest-based ads in the privacy settings, "
                     "and turn off casting, AirPlay or remote-control features you don't use.",
                     {}, {}, {}, 3, {}, {}, false};
            findings << x;
        }
    }

    // Unknown devices.
    if (!unknowns.isEmpty()) {
        QStringList where, macs, bullets;
        for (const auto *d : unknowns) {
            where << shortAddress(d->address, f.subnet);
            if (!d->mac.isEmpty())
                macs << d->mac;
            bullets << QString("%1%2%3").arg(d->address, d->mac.isEmpty() ? QString() : " · " + d->mac,
                                             d->vendor.isEmpty() ? QString() : " · Wi-Fi/network chip by " + d->vendor);
        }
        Finding x;
        x.severity = "low";
        x.title = unknowns.size() == 1 ? "Unidentified device" + (unknowns.first()->vendor.isEmpty() ? QString() : " (" + unknowns.first()->vendor + " chip)")
                                       : QString("%1 unidentified devices").arg(unknowns.size());
        x.device = unknowns.size() == 1 ? "Unknown (" + where.first() + ")" : "Unknown (" + where.join(", ") + ")";
        x.meta = bullets.join("\n");
        x.evidence = "The device has no name REKTify could look up and nothing that identifies its type.";
        x.why = "Cheap smart devices and Android TV boxes are often unidentifiable by default, and some ship with built-in "
                "malware (e.g. BadBox). Anything nobody in the house recognises shouldn't be on the network.";
        x.phrase = "an unidentified device";
        x.hasFix = true;
        x.fix = {"unknown", unknowns.size() == 1 ? "Identify the unknown device" : "Identify the unknown devices",
                 QString("Look up %1 in the router's device list. If nobody in the house recognises it, block it with MAC "
                         "filtering and change the Wi-Fi password.")
                     .arg(macs.isEmpty() ? "the address" + QString(where.size() == 1 ? " " : "es ") + where.join(", ")
                                         : "MAC " + macs.join(", ")),
                 {}, {}, {}, 1, {}, {}, false};
        findings << x;
    }

    // Flat network.
    const int others = f.devices.size() - 1;
    if (iot > 0 && others >= 2 && computers + unknown >= 1) {
        const bool risky = std::any_of(findings.begin(), findings.end(), [](const Finding &x) {
            return x.severity == "high" || x.severity == "critical" || x.title.contains("unidentified", Qt::CaseInsensitive)
                   || x.title.startsWith("Unidentified");
        });
        iotNames.removeDuplicates();
        Finding x;
        x.severity = risky ? "high" : "medium";
        x.title = "Flat network: smart devices, phones and computers share one segment";
        x.device = "Whole LAN";
        x.why = QString("Every device (%1 and your computers) can talk directly to every other device. If one cheap smart device is "
                        "compromised, an attacker can use it to scan and attack your computers. This is the most important "
                        "structural issue.").arg(iotNames.mid(0, 4).join(", "));
        x.phrase = "a flat network where smart-home devices share space with your computers";
        x.hasFix = true;
        x.fix = {"segment", "Separate your smart devices", {}, {},
                 "Long-term upgrade: put your ISP's router in bridge / IP Passthrough mode behind your own router (OPNsense, "
                 "UniFi, GL.iNet, Firewalla) and create separate Trusted, IoT (internet only) and Work networks (VLANs).",
                 {}, 2,
                 {"In the router's Wi-Fi settings, turn on the Guest network with its own strong password.",
                  "Move the TV, speakers, cameras and any unknown devices onto the guest network.",
                  "Keep only trusted computers and phones on the main network."},
                 {}, true};
        findings << x;
    }

    // 2. This computer and its Wi-Fi.
    if (!f.wifiSecurity.isEmpty() || !f.wifiSsid.isEmpty()) {
        const QString s = f.wifiSecurity.toUpper();
        Finding x;
        x.device = "Wi-Fi network";
        x.hasFix = true;
        x.fix = {"wifi", "Tighten Wi-Fi settings", {}, {}, {}, {}, 2,
                 {"In the router's Wi-Fi settings choose WPA3-Personal only if every device supports it. Otherwise use a 16+ "
                  "character random password.",
                  "Turn off WPS.", "If the network name and password are still the sticker defaults, change both."},
                 {}, false};
        if (s.isEmpty() || s == "--" || s.contains("WEP")) {
            x.severity = "high";
            x.title = s.contains("WEP") ? "Wi-Fi uses WEP, which can be cracked in minutes" : "Wi-Fi is open, with no password";
            x.why = "Anyone in range can join or read the traffic.";
            x.fix.phase = 1;
        } else if (s.contains("WPA1") && !s.contains("WPA2") && !s.contains("WPA3")) {
            x.severity = "medium";
            x.title = "Wi-Fi uses the original WPA";
            x.why = "WPA (TKIP) is deprecated and has known attacks.";
        } else if (s.contains("WPA2") && s.contains("WPA3")) {
            x.severity = "lowmed";
            x.title = "Wi-Fi allows WPA2 fallback (WPA2/WPA3 transition mode)";
            x.why = "Transition mode lets an attacker force a connection down to WPA2 and capture data that can be used to crack "
                    "the Wi-Fi password offline. The strength of your Wi-Fi password is what protects you here.";
        } else if (s.contains("WPA2")) {
            x.severity = "low";
            x.title = "Wi-Fi uses WPA2 only";
            x.why = "WPA2's handshake can be captured and the password cracked offline; WPA3 prevents that. A long random "
                    "password makes it impractical.";
        } else {
            x.severity.clear();
            addGood("Wi-Fi", QString("\"%1\" uses %2.").arg(f.wifiSsid, f.wifiSecurity));
        }
        if (!x.severity.isEmpty()) {
            x.meta = QString("\"%1\" · %2").arg(f.wifiSsid, f.wifiSecurity.isEmpty() ? "open" : f.wifiSecurity);
            x.phrase = "Wi-Fi " + x.title.section(' ', 1).toLower();
            findings << x;
        }
    }

    QStringList laptopCode;
    if (!f.publicIpv6.isEmpty()) {
        Finding x;
        x.severity = f.firewallKnown && f.firewallActive ? "low" : "medium";
        x.title = "This computer has a public IPv6 address; only the firewalls protect it";
        x.device = "This computer";
        x.meta = f.publicIpv6.first().section(':', 0, 0) + ":…";
        x.why = QString("Your computer has a real internet address (%1:…) with no NAT in front of it. The router's IPv6 firewall "
                        "and this computer's firewall both need to be on.").arg(f.publicIpv6.first().section(':', 0, 0));
        x.phrase = "a public IPv6 address";
        x.hasFix = true;
        x.fix = {"laptop", "Harden this computer", {}, {}, {}, {}, 2, {}, {}, false};
        laptopCode << "# Firewall covers IPv4 + IPv6 and blocks inbound by default"
                   << "sudo ufw status verbose          # expect: deny (incoming)"
                   << "grep IPV6 /etc/default/ufw       # expect: IPV6=yes";
        findings << x;
    }
    if (f.llmnr) {
        Finding x;
        x.severity = "low";
        x.title = QString("LLMNR%1 listening on all interfaces").arg(f.mdns ? " and mDNS" : "");
        x.device = "This computer";
        x.why = "Old local name-lookup features answering on the network. LLMNR isn't needed and can be abused for spoofing.";
        x.phrase = "LLMNR listening";
        x.hasFix = true;
        x.fix = {"laptop", "Harden this computer", {}, {}, {}, {}, 2, {}, {}, false};
        if (!laptopCode.isEmpty())
            laptopCode << "";
        laptopCode << "# Turn off LLMNR"
                   << "sudo mkdir -p /etc/systemd/resolved.conf.d"
                   << "printf '[Resolve]\\nLLMNR=no\\n' | sudo tee /etc/systemd/resolved.conf.d/no-llmnr.conf"
                   << "sudo systemctl restart systemd-resolved";
        findings << x;
    }
    if (f.dockerChecked && f.dockerPublished > 0) {
        if (!laptopCode.isEmpty())
            laptopCode << "";
        laptopCode << QString("# Docker ports stay loopback-only%1. Re-check after changes:").arg(f.dockerPublic.isEmpty() ? " (already true)" : "")
                   << "docker ps --format '{{.Names}}\\t{{.Ports}}' | grep -v '127.0.0.1' || echo OK";
    }

    // 3. REKTify's own checklist: hardening, CVEs, rootkits, Wazuh, local listeners.
    {
        QVector<HubItem> items = f.system;
        std::stable_sort(items.begin(), items.end(), [](const HubItem &a, const HubItem &b) {
            return Catalog::severityRank(a.severity) < Catalog::severityRank(b.severity);
        });
        int shown = 0;
        QVector<HubItem> rest;
        for (const auto &i : items) {
            if (i.severity == "info")
                continue;
            if (shown >= 6) {
                rest << i;
                continue;
            }
            ++shown;
            Finding x;
            x.severity = i.severity;
            x.title = i.title;
            x.device = "This computer";
            x.meta = i.category + (i.refs.isEmpty() ? QString() : " · " + i.refs.mid(0, 3).join(", "));
            x.evidence = i.summary;
            x.why = i.rationale.isEmpty() ? i.description : i.rationale;
            x.phrase = i.title.left(1).toLower() + i.title.mid(1);
            x.fromChecklist = true;
            x.checklistKey = i.key;
            x.hasFix = true;
            const int phase = (i.severity == "critical" || i.severity == "high") ? 1 : i.severity == "medium" ? 2 : 3;
            QStringList steps = i.remediation.mid(0, 4);
            if (i.action == "fix")
                steps.prepend("REKTify can fix this: open the Checklist, select the item and press Fix (you approve the exact change).");
            x.fix = {"check-" + i.key, i.title, {}, {}, {}, {}, phase, steps, {}, false};
            findings << x;
        }
        if (!rest.isEmpty()) {
            QString worst = "info";
            QStringList titles;
            for (const auto &i : rest) {
                if (Catalog::severityRank(i.severity) < Catalog::severityRank(worst))
                    worst = i.severity;
                if (titles.size() < 8)
                    titles << i.title;
            }
            Finding x;
            x.severity = worst == "critical" || worst == "high" ? "medium" : worst == "info" ? "low" : worst;
            x.title = QString("%1 more item%2 on REKTify's Checklist").arg(rest.size()).arg(rest.size() == 1 ? "" : "s");
            x.device = "This computer";
            x.why = "Smaller hardening gaps, advisories and notes. Each has its explanation and, where possible, a one-click fix "
                    "on the Checklist.";
            x.bullets = titles;
            x.phrase = "smaller checklist items";
            x.fromChecklist = true;
            findings << x;
        }
    }

    // Done right.
    if (f.firewallKnown && f.firewallActive)
        addGood("Firewall", QString("%1 is active%2.").arg(f.firewallManager.isEmpty() ? "A firewall" : f.firewallManager,
                                                           f.firewallDefaultIn == "deny" || f.firewallDefaultIn == "reject"
                                                               ? " and blocks incoming connections by default" : ""));
    {
        QStringList parts;
        if (!f.sshdActive)
            parts << "SSH server off";
        if (f.socketsKnown && f.networkListeners.isEmpty())
            parts << "no network-facing TCP services";
        if (!parts.isEmpty())
            addGood("This computer", parts.join(", ") + ".");
    }
    if (f.dockerChecked && f.dockerPublished > 0 && f.dockerPublic.isEmpty())
        addGood("Docker", "every published port is bound to 127.0.0.1. That's the correct pattern, because Docker's published "
                          "ports bypass ufw.");
    if (f.audited && f.checkCount > 0)
        addGood("Hardening", QString("%1 of %2 checks pass (score %3/100).").arg(f.passCount).arg(f.checkCount).arg(f.score));
    {
        QStringList quiet;
        for (const auto &d : f.devices) {
            const Kind &k = kinds[d.address];
            if (d.self || d.gateway || k.type == "unknown")
                continue;
            const bool flagged = std::any_of(findings.begin(), findings.end(), [&](const Finding &x) {
                return x.device.contains("(" + shortAddress(d.address, f.subnet) + ")");
            });
            if (!flagged && quiet.size() < 4)
                quiet << k.label;
        }
        quiet.removeDuplicates();
        if (!quiet.isEmpty())
            addGood(quiet.size() == 1 ? quiet.first() : quiet.mid(0, quiet.size() - 1).join(", ") + " and " + quiet.last(),
                    "nothing unusual exposed.");
    }

    // Order: most severe first, then the order they were found in.
    std::stable_sort(findings.begin(), findings.end(), [](const Finding &a, const Finding &b) {
        auto r = [](const QString &s) { return s == "critical" ? 0 : s == "high" ? 1 : s == "medium" ? 2 : s == "lowmed" ? 3 : 4; };
        return r(a.severity) < r(b.severity);
    });

    int critical = 0, high = 0, medium = 0, low = 0;
    QVariantList outFindings;
    QHash<QString, QStringList> refsByFix;
    QVector<Fix> fixes;
    QHash<QString, int> fixIndex;
    for (int n = 0; n < findings.size(); ++n) {
        const Finding &x = findings[n];
        const QString id = QString("F%1").arg(n + 1);
        if (x.severity == "critical")
            ++critical;
        else if (x.severity == "high")
            ++high;
        else if (x.severity == "medium")
            ++medium;
        else
            ++low;
        outFindings << QVariantMap{{"id", id}, {"severity", x.severity}, {"severityLabel", sevLabel(x.severity)},
                                   {"title", x.title}, {"device", x.device}, {"meta", x.meta}, {"evidence", x.evidence},
                                   {"why", x.why}, {"bullets", x.bullets}, {"checklist", x.fromChecklist},
                                   {"checklistKey", x.checklistKey}};
        if (!x.hasFix)
            continue;
        refsByFix[x.fix.key] << id;
        if (!fixIndex.contains(x.fix.key)) {
            fixIndex.insert(x.fix.key, fixes.size());
            fixes << x.fix;
        } else {
            Fix &have = fixes[fixIndex[x.fix.key]];
            have.phase = std::min(have.phase, x.fix.phase);
        }
    }
    if (fixIndex.contains("laptop"))
        fixes[fixIndex["laptop"]].code = laptopCode.join('\n');

    // Hygiene that applies to every network.
    fixes << Fix{"dns", "Encrypt DNS on this computer", {},
                 "sudo mkdir -p /etc/systemd/resolved.conf.d\n"
                 "sudo tee /etc/systemd/resolved.conf.d/dot.conf <<'EOF'\n[Resolve]\n"
                 "DNS=1.1.1.2#security.cloudflare-dns.com 1.0.0.2#security.cloudflare-dns.com\nDNSOverTLS=yes\nEOF\n"
                 "sudo systemctl restart systemd-resolved",
                 {}, "1.1.1.2 is Cloudflare's malware-blocking resolver. For the whole house, use Pi-hole, AdGuard Home or NextDNS on your own router.",
                 3, {}, {}, false};
    fixes << Fix{"outside", "Test from the outside",
                 "From a phone on cellular data, run GRC ShieldsUP (grc.com/shieldsup) against your public IP. Everything should "
                 "show as stealth or closed." + QString(f.publicIpv6.isEmpty() ? "" : " Use an IPv6 port-check site against this computer's IPv6 address."),
                 {}, {}, {}, 3, {}, {}, false};
    fixes << Fix{"watch", "Watch for new devices",
                 "REKTify's Network → Port scan has a New-device watch: run it weekly and it lists anything that joined since you "
                 "last accepted the list. From a terminal:",
                 QString("nmap -sn %1 -oG - | awk '/Up/{print $2}' | sort > /tmp/lan-now.txt\n"
                         "diff ~/.lan-baseline.txt /tmp/lan-now.txt && echo \"no new devices\"").arg(f.subnet.isEmpty() ? "192.168.1.0/24" : f.subnet),
                 {}, {}, 3, {}, {}, false};
    fixes << Fix{"rescan", "Re-run this report every quarter", "Also re-run it after adding any new smart device.", {}, {}, {}, 3, {}, {}, false};

    static const QStringList phaseNames{"Today", "This week", "This month and ongoing"};
    static const QStringList phaseTimes{"about 30 minutes", "about 1 hour", "hygiene"};
    QVariantList plan;
    int number = 0;
    for (int phase = 1; phase <= 3; ++phase) {
        QVariantList steps;
        for (const auto &fx : fixes) {
            if (fx.phase != phase)
                continue;
            QVariantMap m = fixToMap(fx);
            m["number"] = ++number;
            m["refs"] = refsByFix.value(fx.key);
            steps << m;
        }
        if (!steps.isEmpty())
            plan << QVariantMap{{"phase", phase}, {"name", phaseNames[phase - 1]}, {"time", phaseTimes[phase - 1]}, {"steps", steps}};
    }

    // The inventory.
    QVariantList devices;
    QVector<Device> sorted = f.devices;
    std::sort(sorted.begin(), sorted.end(), [](const Device &a, const Device &b) {
        if (a.gateway != b.gateway)
            return a.gateway;
        if (a.self != b.self)
            return a.self;
        return QHostAddress(a.address).toIPv4Address() < QHostAddress(b.address).toIPv4Address();
    });
    static const QList<int> riskyPorts{21, 23, 1080, 1433, 3306, 3389, 5432, 5900, 6379, 9200, 11211, 27017};
    for (const auto &d : sorted) {
        QVector<int> ps;
        QVariantList hot;
        for (const auto &p : d.ports) {
            ps << p.port;
            if (riskyPorts.contains(p.port))
                hot << p.port;
        }
        QString ports = ps.isEmpty() ? QString("none") : portRanges(ps);
        if (d.self) {
            QStringList extra;
            if (f.llmnr)
                extra << "UDP 5355";
            if (f.mdns)
                extra << "UDP 5353";
            ports = f.networkListeners.isEmpty() ? "none" + (extra.isEmpty() ? QString() : " (" + extra.join(", ") + ")")
                                                 : f.networkListeners.join(", ");
        } else if (!f.servicesScanned) {
            ports = "not scanned";
        }
        const Kind &k = kinds[d.address];
        devices << QVariantMap{{"address", d.address}, {"short", shortAddress(d.address, f.subnet)},
                               {"device", k.label}, {"name", d.name}, {"unknown", k.type == "unknown"},
                               {"vendor", d.self ? QString("—") : d.vendor.isEmpty() ? QString("—") : d.vendor},
                               {"mac", d.mac}, {"ports", ports}, {"hot", hot}};
    }

    // Posture and the summary.
    QString posture, level;
    if (critical > 0) {
        posture = "Critical";
        level = "critical";
    } else if (high >= 3) {
        posture = "Weak";
        level = "high";
    } else if (high >= 1 || medium >= 3) {
        posture = "Moderate";
        level = "medium";
    } else if (medium >= 1) {
        posture = "Good";
        level = "low";
    } else {
        posture = "Strong";
        level = "good";
    }

    QStringList summary;
    if (critical > 0)
        summary << QString("Something on your network needs attention today: <b>%1</b>.").arg(findings.first().phrase.toHtmlEscaped());
    else if (high > 0)
        summary << "Nothing on your network is critically exposed.";
    else
        summary << "Nothing on your network is seriously exposed.";
    const bool routerQuiet = std::any_of(good.begin(), good.end(), [](const QVariant &g) { return g.toMap().value("label") == "Router"; });
    const bool selfQuiet = f.socketsKnown && f.networkListeners.isEmpty();
    if (routerQuiet && selfQuiet)
        summary << "The router shows no unexpected services, and this computer exposes almost nothing.";
    else if (routerQuiet)
        summary << "The router shows no unexpected services.";
    else if (selfQuiet)
        summary << "This computer exposes almost nothing to the network.";
    QStringList risks;
    for (const auto &x : findings)
        if ((x.severity == "high" || x.severity == "medium" || x.severity == "critical") && risks.size() < 4 && !x.phrase.isEmpty())
            risks << "<b>" + x.phrase.toHtmlEscaped() + "</b>";
    if (!risks.isEmpty()) {
        const QString list = risks.size() == 1 ? risks.first() : risks.mid(0, risks.size() - 1).join(", ") + " and " + risks.last();
        summary << QString("The real risks are: %1.").arg(list);
    } else if (findings.isEmpty()) {
        summary << "REKTify found nothing to fix. Keep the hygiene steps below going.";
    } else {
        summary << "What's left are small improvements, listed below in the order to do them.";
    }

    // What this report could and couldn't see.
    QStringList limits;
    limits << (f.privileged ? "The hardening audit ran with administrator rights. The network scan still used TCP connects only: no UDP "
                              "scan or OS fingerprinting."
                            : "The scan ran without admin rights (TCP only). No UDP scan, OS fingerprinting or logged-in checks.");
    if (!f.nmap)
        limits << "nmap isn't installed, so devices came from this computer's neighbour table only and their ports weren't "
                  "scanned. Install nmap for a full report.";
    limits << "Devices that were asleep or offline during the scan may not appear.";
    limits << "The router was not tested from the internet side (see \"Test from the outside\").";
    if (!f.firewallKnown)
        limits << "The firewall's rules weren't read (that needs administrator rights): run the report with admin checks.";
    if (!f.audited)
        limits << "REKTify's hardening checks didn't run.";
    limits << "Proxies were only asked which logins they accept; nothing was relayed through them.";

    QVariantList outDevices = devices;
    return {{"title", "Home Network Security Report"},
            {"date", f.date},
            {"subnet", f.subnet.isEmpty() ? QString("—") : f.subnet},
            {"scannedFrom", QString("%1 (%2)").arg(f.hostname, f.selfAddress.isEmpty() ? QString("offline") : f.selfAddress)},
            {"posture", posture},
            {"level", level},
            {"deviceCount", int(f.devices.size())},
            {"critical", critical},
            {"high", high},
            {"medium", medium},
            {"low", low},
            {"summary", summary.join(' ')},
            {"findings", outFindings},
            {"good", good},
            {"devices", outDevices},
            {"plan", plan},
            {"limitations", limits},
            {"privileged", f.privileged}};
}

// -- Running it -----------------------------------------------------------------

SecurityReport::SecurityReport(Backend *backend, Hub *hub, Network *network, PortScanner *scanner, RektifyFilePicker *picker,
                               const QString &statePath, QObject *parent)
    : QObject(parent), m_backend(backend), m_hub(hub), m_network(network), m_scanner(scanner), m_picker(picker),
      m_statePath(statePath) {
    load();
}

SecurityReport::~SecurityReport() {
    ++m_generation;
    disconnect(m_wait);
    if (m_proc) {
        disconnect(m_proc, nullptr, this, nullptr);
        m_proc->kill();
        m_proc->waitForFinished(500);
    }
}

bool SecurityReport::nmapInstalled() const {
    return !QStandardPaths::findExecutable("nmap").isEmpty();
}

QString SecurityReport::statePath() const {
    return m_statePath.isEmpty() ? QDir::homePath() + "/.local/state/rektify/report.json" : m_statePath;
}

void SecurityReport::load() {
    QFile file(statePath());
    if (file.open(QIODevice::ReadOnly))
        m_report = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

void SecurityReport::save() const {
    const QString path = statePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    // Your network's layout: readable by you only.
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(QJsonObject::fromVariantMap(m_report)).toJson(QJsonDocument::Compact));
    file.commit();
}

QVariantList SecurityReport::steps() const {
    QVariantList out;
    for (const auto &s : m_steps)
        out << QVariantMap{{"id", s.id}, {"label", s.label}, {"state", s.state}, {"note", s.note}};
    return out;
}

void SecurityReport::dismissMessage() {
    m_message.clear();
    m_error.clear();
    emit changed();
}

void SecurityReport::addStep(const QString &id, const QString &label, std::function<void()> start) {
    Step s;
    s.id = id;
    s.label = label;
    s.start = std::move(start);
    m_steps << s;
}

void SecurityReport::exec(const QString &program, const QStringList &args, int timeoutMs,
                          std::function<void(bool ok, const QByteArray &out)> done) {
    if (QStandardPaths::findExecutable(program).isEmpty()) {
        done(false, {});
        return;
    }
    auto *p = new QProcess(this);
    m_proc = p;
    p->setProcessChannelMode(QProcess::SeparateChannels);
    const int gen = m_generation;
    auto fired = std::make_shared<bool>(false);
    auto complete = [this, p, gen, done, fired](bool ok) {
        if (*fired)
            return;
        *fired = true;
        const QByteArray out = p->readAllStandardOutput();
        p->deleteLater();
        if (gen == m_generation)
            done(ok, out);
    };
    connect(p, &QProcess::finished, this, [complete](int code, QProcess::ExitStatus status) {
        complete(status == QProcess::NormalExit && code == 0);
    });
    connect(p, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            complete(false);
    });
    QTimer::singleShot(timeoutMs, p, [p] {
        if (p->state() != QProcess::NotRunning)
            p->kill();
    });
    p->start(program, args);
}

void SecurityReport::waitForBackend(std::function<void()> done) {
    if (!m_backend || !m_backend->busy()) {
        done();
        return;
    }
    disconnect(m_wait);
    const int gen = m_generation;
    m_wait = connect(m_backend, &Backend::busyChanged, this, [this, done, gen] {
        if (m_backend->busy())
            return;
        disconnect(m_wait);
        if (gen == m_generation)
            done();
    });
}

void SecurityReport::run(bool privileged) {
    if (m_running)
        return;
    ++m_generation;
    m_running = true;
    m_privileged = privileged;
    m_error.clear();
    m_message.clear();
    m_steps.clear();
    m_current = -1;
    m_facts = Facts{};
    m_facts.date = QDate::currentDate().toString(Qt::ISODate);
    m_facts.hostname = QHostInfo::localHostName();
    m_facts.privileged = privileged;
    m_facts.nmap = nmapInstalled();

    // 1. This computer.
    addStep("local", "This computer: sockets, routes, SSH, Docker, Wi-Fi", [this] {
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack))
                continue;
            for (const auto &e : iface.addressEntries()) {
                const QHostAddress a = e.ip();
                if (a.protocol() == QAbstractSocket::IPv6Protocol && a.isGlobal() && !a.isUniqueLocalUnicast() && !a.isLinkLocal())
                    m_facts.publicIpv6 << a.toString();
            }
        }
        if (m_network)
            m_network->refreshSockets();
        exec("ip", {"-j", "route", "show", "default"}, 5000, [this](bool, const QByteArray &out) {
            const auto routes = QJsonDocument::fromJson(out).array();
            if (!routes.isEmpty()) {
                const auto r = routes.first().toObject();
                m_facts.gateway = r.value("gateway").toString();
                m_facts.selfAddress = r.value("prefsrc").toString();
            }
            const QStringList nets = m_scanner ? m_scanner->localNetworks() : QStringList{};
            for (const auto &n : nets)
                if (m_facts.subnet.isEmpty() || inSubnet(m_facts.gateway, n))
                    m_facts.subnet = n;
            exec("systemctl", {"is-active", "sshd"}, 5000, [this](bool ok, const QByteArray &) {
                m_facts.sshdActive = ok;
                exec("docker", {"ps", "--format", "{{.Ports}}"}, 8000, [this](bool ok, const QByteArray &out) {
                    if (ok) {
                        m_facts.dockerChecked = true;
                        static const QRegularExpression pub(R"(([0-9a-f.:\[\]]+):(\d+)->)");
                        for (const QString &line : QString::fromUtf8(out).split('\n')) {
                            auto it = pub.globalMatch(line);
                            while (it.hasNext()) {
                                const auto m = it.next();
                                ++m_facts.dockerPublished;
                                const QString host = m.captured(1);
                                if (host != "127.0.0.1" && host != "[::1]" && host != "::1")
                                    m_facts.dockerPublic << host + ":" + m.captured(2);
                            }
                        }
                    }
                    exec("nmcli", {"-t", "-f", "ACTIVE,SSID,SECURITY", "dev", "wifi"}, 8000, [this](bool ok, const QByteArray &out) {
                        if (ok) {
                            const auto w = parseNmcliWifi(QString::fromUtf8(out));
                            m_facts.wifiSsid = w.first;
                            m_facts.wifiSecurity = w.second;
                        }
                        finishStep("done", m_facts.subnet.isEmpty() ? "not on a private network" : m_facts.subnet);
                    });
                });
            });
        });
    });

    // 2. Hardening checks, as you or (when asked) as root.
    addStep("audit", privileged ? "Hardening audit (administrator)" : "Hardening audit (no admin rights)", [this] {
        if (!m_backend) {
            finishStep("skipped");
            return;
        }
        const bool need = !m_backend->audited() || (m_privileged && !m_backend->privileged());
        if (!need) {
            finishStep("done", "using the audit from " + m_backend->auditedAt());
            return;
        }
        waitForBackend([this] {
            m_backend->runAudit(m_privileged);
            waitForBackend([this] { finishStep(m_backend->audited() ? "done" : "failed"); });
        });
    });

    // 3. The firewall, which only root can read.
    if (privileged) {
        addStep("firewall", "Firewall rules (administrator)", [this] {
            if (!m_network) {
                finishStep("skipped");
                return;
            }
            waitForBackend([this] {
                m_network->auditFirewall();
                waitForBackend([this] { finishStep("done"); });
            });
        });
    }

    // 4. Devices.
    addStep("discover", "Find devices on the network", [this] {
        if (m_facts.subnet.isEmpty()) {
            finishStep("skipped", "not on a private network");
            return;
        }
        auto addSelf = [this] {
            const bool have = std::any_of(m_facts.devices.begin(), m_facts.devices.end(), [this](const Device &d) { return d.address == m_facts.selfAddress; });
            if (!have && !m_facts.selfAddress.isEmpty()) {
                Device d;
                d.address = m_facts.selfAddress;
                m_facts.devices << d;
            }
            for (auto &d : m_facts.devices) {
                d.self = d.address == m_facts.selfAddress;
                d.gateway = d.address == m_facts.gateway;
            }
        };
        if (!m_facts.nmap) {
            addSelf();
            finishStep("skipped", "nmap isn't installed");
            return;
        }
        exec("nmap", {"-sn", "-T4", "-oX", "-", m_facts.subnet}, 5 * 60 * 1000, [this, addSelf](bool ok, const QByteArray &out) {
            for (const auto &h : PortScanner::parseNmapXml(out)) {
                if (!h.up)
                    continue;
                Device d;
                d.address = h.address;
                d.name = h.name;
                m_facts.devices << d;
            }
            addSelf();
            finishStep(ok ? "done" : "failed", QString("%1 device%2").arg(m_facts.devices.size()).arg(m_facts.devices.size() == 1 ? "" : "s"));
        });
    });

    // 5. MAC addresses and vendors, from the neighbour table the sweep filled.
    addStep("vendors", "Identify devices by MAC vendor", [this] {
        exec("ip", {"-j", "neigh"}, 5000, [this](bool, const QByteArray &out) {
            const auto macs = parseNeigh(out);
            // Devices nmap missed but the kernel has talked to recently.
            for (auto it = macs.begin(); it != macs.end(); ++it) {
                if (!Net::isPrivateAddress(it.key()) || !inSubnet(it.key(), m_facts.subnet))
                    continue;
                if (std::none_of(m_facts.devices.begin(), m_facts.devices.end(), [&](const Device &d) { return d.address == it.key(); })) {
                    Device d;
                    d.address = it.key();
                    d.gateway = d.address == m_facts.gateway;
                    m_facts.devices << d;
                }
            }
            const auto table = loadVendors("/usr/share/nmap/nmap-mac-prefixes");
            for (auto &d : m_facts.devices) {
                d.mac = macs.value(d.address);
                if (!d.mac.isEmpty())
                    d.vendor = vendorFor(d.mac, table);
            }
            finishStep("done");
        });
    });

    // 6. What each device offers.
    addStep("services", "Scan each device's services (nmap, safe scripts)", [this] {
        QStringList targets;
        for (const auto &d : m_facts.devices)
            if (!d.self)
                targets << d.address;
        if (!m_facts.nmap || targets.isEmpty()) {
            finishStep("skipped", m_facts.nmap ? "no other devices" : "nmap isn't installed");
            return;
        }
        const QStringList args{"-sT", "-sV", "--version-light", "-T4", "-Pn", "--open", kReportPorts, "300",
                               "--script", kReportScripts, "-oX", "-"};
        exec("nmap", args + targets, 25 * 60 * 1000, [this](bool ok, const QByteArray &out) {
            for (const auto &h : PortScanner::parseNmapXml(out)) {
                for (auto &d : m_facts.devices) {
                    if (d.address != h.address)
                        continue;
                    d.ports = h.ports;
                    d.scripts = h.scripts;
                    if (d.name.isEmpty())
                        d.name = h.name;
                }
            }
            m_facts.servicesScanned = ok || !out.isEmpty();
            finishStep(ok ? "done" : "failed", ok ? QString() : "nmap stopped early; the report uses what it found");
        });
    });

    // 7. Put it together.
    addStep("report", "Write the report", [this] {
        collectFromApp();
        m_report = analyze(m_facts);
        m_report["generatedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        save();
        finishStep("done");
    });

    m_phase = "Starting…";
    emit changed();
    next();
}

// What the rest of REKTify already knows: the audit, the firewall, sockets
// and the checklist.
void SecurityReport::collectFromApp() {
    if (m_backend && m_backend->audited()) {
        m_facts.audited = true;
        m_facts.score = m_backend->score();
        const QVariantMap c = m_backend->counts();
        m_facts.passCount = c.value("pass").toInt();
        m_facts.checkCount = m_backend->checkCount();
    }
    if (m_network) {
        const QVariantMap fw = m_network->firewall();
        if (fw.value("collected").toBool()) {
            m_facts.firewallKnown = true;
            m_facts.firewallManager = fw.value("manager").toString();
            m_facts.firewallActive = !m_facts.firewallManager.isEmpty();
            m_facts.firewallDefaultIn = fw.value("ufw").toMap().value("defaultIn").toString();
        }
        const QVariantList ls = m_network->listeners();
        m_facts.socketsKnown = !ls.isEmpty();
        for (const auto &v : ls) {
            const auto m = v.toMap();
            const QString scope = m.value("scope").toString();
            if (scope == "local" || scope == "containers")
                continue;
            const int port = m.value("port").toInt();
            const QString proto = m.value("proto").toString();
            if (proto.startsWith("udp") && port == 5355)
                m_facts.llmnr = true;
            else if (proto.startsWith("udp") && port == 5353)
                m_facts.mdns = true;
            else if (proto.startsWith("tcp") && port != 5355)
                m_facts.networkListeners << QString("%1/%2").arg(proto).arg(port);
        }
        m_facts.networkListeners.removeDuplicates();
    }
    if (m_hub) {
        for (const auto &i : m_hub->checklist()->items()) {
            if (i.state != "open")
                continue;
            if (i.source == "link" || i.source == "mail" || i.key.startsWith("network:lan:"))
                continue;
            m_facts.system << i;
        }
    }
}

void SecurityReport::next() {
    ++m_current;
    if (m_current >= m_steps.size()) {
        finish();
        return;
    }
    Step &s = m_steps[m_current];
    s.state = "running";
    m_phase = s.label + "…";
    emit changed();
    s.start();
}

void SecurityReport::finishStep(const QString &state, const QString &note) {
    if (!m_running || m_current < 0 || m_current >= m_steps.size())
        return;
    m_steps[m_current].state = state;
    m_steps[m_current].note = note;
    // Let the event loop breathe between steps.
    QTimer::singleShot(0, this, [this, gen = m_generation] {
        if (gen == m_generation)
            next();
    });
}

void SecurityReport::finish() {
    m_running = false;
    m_phase.clear();
    m_message = QString("Report ready: %1 finding%2 across %3 device%4.")
                    .arg(m_report.value("findings").toList().size())
                    .arg(m_report.value("findings").toList().size() == 1 ? "" : "s")
                    .arg(m_report.value("deviceCount").toInt())
                    .arg(m_report.value("deviceCount").toInt() == 1 ? "" : "s");
    emit changed();
}

void SecurityReport::fail(const QString &message) {
    m_running = false;
    m_error = message;
    m_phase.clear();
    emit changed();
}

void SecurityReport::stop() {
    if (!m_running)
        return;
    ++m_generation;
    disconnect(m_wait);
    if (m_proc) {
        m_proc->kill();
    }
    for (auto &s : m_steps)
        if (s.state == "running" || s.state == "pending")
            s.state = "skipped";
    m_running = false;
    m_phase.clear();
    m_message = "Stopped. The last finished report is still shown.";
    emit changed();
}

// -- Export ------------------------------------------------------------------------

void SecurityReport::saveTo(const QString &title, const QString &name, std::function<QString(const QString &path)> write) {
    if (!m_picker) {
        m_error = "Saving needs xdg-desktop-portal, which isn't available.";
        emit changed();
        return;
    }
    m_picker->saveFile(title, name, [this, write](const QString &path, const QString &error) {
        if (path.isEmpty()) {
            if (!error.isEmpty()) {
                m_error = error;
                emit changed();
            }
            return;
        }
        const QString problem = write(path);
        if (problem.isEmpty())
            m_message = "Saved " + path + ". It describes your network: keep it private.";
        else
            m_error = problem;
        emit changed();
    });
}

void SecurityReport::exportHtml() {
    if (m_report.isEmpty())
        return;
    const QString doc = html(m_report);
    saveTo("Save security report", QString("network-security-report-%1.html").arg(m_report.value("date").toString()),
           [doc](const QString &path) -> QString {
               QSaveFile file(path);
               if (file.open(QIODevice::WriteOnly))
                   file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
               if (!file.isOpen() || file.write(doc.toUtf8()) < 0 || !file.commit())
                   return "Couldn't save " + path + ": " + file.errorString();
               return {};
           });
}

void SecurityReport::exportPdf() {
    if (m_report.isEmpty())
        return;
    const QString doc = html(m_report);
    saveTo("Save security report", QString("network-security-report-%1.pdf").arg(m_report.value("date").toString()),
           [doc](const QString &path) -> QString {
               QPdfWriter pdf(path);
               if (!pdf.setPageSize(QPageSize(QPageSize::Letter)))
                   return "Couldn't set up the PDF.";
               pdf.setPageMargins(QMarginsF(14, 14, 14, 14), QPageLayout::Millimeter);
               pdf.setResolution(144);
               pdf.setTitle("Network Security Report");
               pdf.setCreator("REKTify");
               QTextDocument text;
               text.setDocumentMargin(0);
               text.setHtml(doc);
               text.setPageSize(pdf.pageLayout().paintRectPixels(pdf.resolution()).size());
               text.print(&pdf);
               if (!QFileInfo(path).exists())
                   return "Couldn't write " + path + ".";
               QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
               return {};
           });
}

QString SecurityReport::html(const QVariantMap &r) {
    // Written for two renderers: browsers, and QTextDocument for the PDF,
    // which only understands HTML 4-style layout (tables, bgcolor, width
    // attributes) and a little CSS. So: tables for every box.
    auto e = [](const QString &s) { return s.toHtmlEscaped(); };
    auto sevColor = [](const QString &sev) {
        if (sev == "critical")
            return QString("#b42318");
        if (sev == "high")
            return QString("#e0532f");
        if (sev == "medium")
            return QString("#e0a106");
        if (sev == "lowmed")
            return QString("#8aa62f");
        return QString("#2e8b57");
    };
    auto pill = [&](const QString &sev, const QString &label) {
        const QString fg = sev == "medium" ? "#1d1d1d" : "#ffffff";
        return QString("<span style=\"background-color:%1;color:%2;font-size:7pt;font-weight:bold\">&nbsp;%3&nbsp;</span>")
            .arg(sevColor(sev), fg, e(label));
    };
    auto list = [&](const QStringList &items, bool ordered) {
        if (items.isEmpty())
            return QString();
        QString out = ordered ? "<ol>" : "<ul>";
        for (const auto &i : items)
            out += "<li>" + e(i) + "</li>";
        return out + (ordered ? "</ol>" : "</ul>");
    };
    auto code = [&](const QString &text) {
        return "<table width=\"100%\" cellpadding=\"10\" cellspacing=\"0\" bgcolor=\"#121725\" class=\"code\"><tr><td><pre style=\"color:#e6e9ef\">"
               + e(text) + "</pre></td></tr></table>";
    };
    auto heading = [&](const QString &text) {
        return "<h2>" + e(text) + "</h2><table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr><td bgcolor=\"#1f2430\" height=\"3\" style=\"font-size:1px;line-height:3px\"></td></tr></table>";
    };
    const QString level = r.value("level").toString();
    const QString postureColor = level == "critical" ? "#b42318" : level == "high" ? "#e0532f" : level == "medium" ? "#d99a00"
                                 : level == "low" ? "#5a8f29" : "#2e8b57";
    const QString title = e(r.value("title").toString());

    QString h;
    h += "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>" + title + "</title><style>"
         "body{font-family:'Noto Sans','Segoe UI',sans-serif;color:#1f2430;font-size:10pt;max-width:860px;margin:24px auto}"
         "h2{font-size:15pt;margin:22px 0 4px}"
         "table.grid th{text-align:left;font-size:7.5pt;color:#6b7385;padding:6px}"
         "table.grid td{padding:6px;border-bottom:1px solid #e3e6ec;vertical-align:top}"
         ".cap{color:#6b7385;font-size:7.5pt}.big{font-size:20pt;font-weight:bold}"
         ".mono{font-family:'JetBrains Mono','DejaVu Sans Mono',monospace;font-size:8.5pt}"
         ".muted{color:#6b7385}.small{color:#6b7385;font-size:8.5pt}"
         "pre{font-family:'JetBrains Mono','DejaVu Sans Mono',monospace;font-size:8pt;white-space:pre-wrap;margin:0}"
         "table.code{border-radius:7px}table.box{border-radius:8px}"
         "</style></head><body>";

    // Banner.
    h += "<table width=\"100%\" cellpadding=\"22\" cellspacing=\"0\" bgcolor=\"#161b2b\" class=\"box\" "
         "style=\"background:linear-gradient(90deg,#161b2b 60%,#1f3f8a)\"><tr><td>"
         "<div style=\"color:#9aa8c7;font-size:8pt;letter-spacing:3px\">SECURITY ASSESSMENT · CONFIDENTIAL</div>"
         "<div style=\"color:#ffffff;font-size:22pt;font-weight:bold\">" + title + "</div>"
         "<div style=\"color:#c9d2e6;font-size:9pt\"><b style=\"color:#ffffff\">Date</b> " + e(r.value("date").toString())
         + " &nbsp;&nbsp;&nbsp; <b style=\"color:#ffffff\">Subnet</b> " + e(r.value("subnet").toString())
         + " &nbsp;&nbsp;&nbsp; <b style=\"color:#ffffff\">Scanned from</b> " + e(r.value("scannedFrom").toString()) + "</div></td></tr></table>";

    // Stat cards.
    auto card = [&](const QString &cap, const QString &value, const QString &color) {
        return "<td width=\"25%\" style=\"border:1px solid #dfe3ea\"><div class=\"cap\">" + cap + "</div><div class=\"big\" style=\"color:"
               + color + "\">" + value + "</div></td>";
    };
    h += "<p></p><table width=\"100%\" cellpadding=\"12\" cellspacing=\"8\" border=\"0\"><tr>"
         + card("OVERALL POSTURE", e(r.value("posture").toString()), postureColor)
         + card("DEVICES FOUND", QString::number(r.value("deviceCount").toInt()), "#1f2430")
         + card("HIGH-PRIORITY ISSUES", QString::number(r.value("critical").toInt() + r.value("high").toInt()),
                r.value("critical").toInt() + r.value("high").toInt() > 0 ? "#e0532f" : "#1f2430")
         + card("MEDIUM / LOW", QString::number(r.value("medium").toInt()) + " <span class=\"small\">/</span> " + QString::number(r.value("low").toInt()),
                "#1f2430")
         + "</tr></table>";

    // 1 · Summary and the findings table. r["summary"] carries <b> tags we
    // wrote ourselves around escaped text.
    h += heading("1 · Executive summary") + "<p>" + r.value("summary").toString() + "</p>";
    const QVariantList findings = r.value("findings").toList();
    if (!findings.isEmpty()) {
        h += "<table class=\"grid\" width=\"100%\" cellspacing=\"0\" cellpadding=\"6\"><tr><th>#</th><th>FINDING</th><th>DEVICE</th><th>SEVERITY</th></tr>";
        int row = 0;
        for (const auto &v : findings) {
            const auto f = v.toMap();
            h += QString("<tr%1><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>")
                     .arg(row++ % 2 ? " bgcolor=\"#f5f6f8\"" : "", e(f["id"].toString()), e(f["title"].toString()),
                          e(f["device"].toString()), pill(f["severity"].toString(), f["severityLabel"].toString()));
        }
        h += "</table>";
    }
    const QVariantList good = r.value("good").toList();
    if (!good.isEmpty()) {
        h += "<p></p><table width=\"100%\" cellpadding=\"0\" cellspacing=\"0\" class=\"box\"><tr><td width=\"5\" bgcolor=\"#2e8b57\"></td>"
             "<td bgcolor=\"#eef7f0\" style=\"padding:10px 16px\"><div style=\"color:#2e6b45;font-weight:bold;font-size:11pt\">✓ What's already done right</div><ul>";
        for (const auto &v : good) {
            const auto g = v.toMap();
            h += "<li><b>" + e(g["label"].toString()) + ":</b> " + e(g["text"].toString()) + "</li>";
        }
        h += "</ul></td></tr></table>";
    }

    // 2 · Inventory.
    h += heading("2 · Device inventory")
         + "<table class=\"grid\" width=\"100%\" cellspacing=\"0\" cellpadding=\"6\"><tr><th>IP</th><th>DEVICE</th><th>VENDOR (MAC)</th><th>OPEN TCP PORTS</th></tr>";
    int row = 0;
    for (const auto &v : r.value("devices").toList()) {
        const auto d = v.toMap();
        QString ports = e(d["ports"].toString());
        for (const auto &hot : d["hot"].toList()) {
            const QString p = QString::number(hot.toInt());
            ports.replace(QRegularExpression("\\b" + p + "\\b"), "<b style=\"color:#e0532f\">" + p + "</b>");
        }
        const QString dev = d["unknown"].toBool() ? "<b>" + e(d["device"].toString()) + "</b>" : e(d["device"].toString());
        const QString vendor = e(d["vendor"].toString())
                               + (d["mac"].toString().isEmpty() ? QString() : "<br><span class=\"mono muted\">" + e(d["mac"].toString()) + "</span>");
        h += QString("<tr%1><td class=\"mono\">%2</td><td>%3</td><td>%4</td><td class=\"mono\">%5</td></tr>")
                 .arg(row++ % 2 ? " bgcolor=\"#f5f6f8\"" : "", e(d["short"].toString()), dev, vendor, ports);
    }
    h += "</table>";

    // 3 · Findings in detail.
    if (!findings.isEmpty()) {
        h += heading("3 · Findings in detail");
        for (const auto &v : findings) {
            const auto f = v.toMap();
            const QString sev = f["severity"].toString();
            h += "<p></p><table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"box\" style=\"border:1px solid #e3e6ec\"><tr>"
                 "<td width=\"5\" bgcolor=\"" + sevColor(sev) + "\"></td><td style=\"padding:10px 16px\">";
            h += "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr><td><span class=\"muted\">" + e(f["id"].toString())
                 + "</span>&nbsp; <b style=\"font-size:11pt\">" + e(f["title"].toString()) + "</b></td><td align=\"right\">"
                 + pill(sev, f["severityLabel"].toString()) + "</td></tr></table>";
            if (!f["meta"].toString().isEmpty())
                h += "<div class=\"mono muted\">" + e(f["meta"].toString()).replace("\n", "<br>") + "</div>";
            if (!f["evidence"].toString().isEmpty())
                h += "<p><b>Evidence:</b> " + e(f["evidence"].toString()) + "</p>";
            if (!f["why"].toString().isEmpty())
                h += "<p><b>Why it matters:</b> " + e(f["why"].toString()) + "</p>";
            h += list(f["bullets"].toStringList(), false);
            h += "</td></tr></table>";
        }
    }

    // 4 · The plan.
    h += heading("4 · Step-by-step hardening plan") + "<p class=\"small\">Work through these in order. Each phase builds on the one before.</p>";
    for (const auto &pv : r.value("plan").toList()) {
        const auto ph = pv.toMap();
        h += QString("<p></p><table width=\"100%\" cellpadding=\"9\" cellspacing=\"0\" bgcolor=\"#161b2b\" class=\"box\"><tr><td>"
                     "<b style=\"color:#ffffff;font-size:11pt\">Phase %1 · %2</b> &nbsp;<span style=\"color:#9aa8c7\">%3</span></td></tr></table>")
                 .arg(ph["phase"].toInt()).arg(e(ph["name"].toString()), e(ph["time"].toString()));
        for (const auto &sv : ph["steps"].toList()) {
            const auto s = sv.toMap();
            h += "<p style=\"margin-top:14px\"><span style=\"background-color:#2f6fe4;color:#ffffff;font-weight:bold\">&nbsp;"
                 + QString::number(s["number"].toInt()) + "&nbsp;</span>&nbsp; <b style=\"font-size:11pt\">" + e(s["title"].toString()) + "</b>";
            for (const auto &ref : s["refs"].toStringList())
                h += " <span style=\"color:#2f6fe4;font-size:7.5pt\">[" + e(ref) + "]</span>";
            if (s["biggest"].toBool())
                h += " <span style=\"background-color:#e0532f;color:#ffffff;font-size:7pt;font-weight:bold\">&nbsp;BIGGEST WIN&nbsp;</span>";
            h += "</p>";
            if (!s["body"].toString().isEmpty())
                h += "<p>" + e(s["body"].toString()) + "</p>";
            h += list(s["steps"].toStringList(), true) + list(s["bullets"].toStringList(), false);
            if (!s["code"].toString().isEmpty())
                h += code(s["code"].toString());
            if (!s["codeNote"].toString().isEmpty())
                h += "<p class=\"small\">" + e(s["codeNote"].toString()) + "</p>";
            if (!s["callout"].toString().isEmpty())
                h += "<table width=\"100%\" cellpadding=\"10\" cellspacing=\"0\" bgcolor=\"#fff6dc\" class=\"box\" style=\"border:1px solid #f0dc9a\"><tr><td>"
                     + e(s["callout"].toString()) + "</td></tr></table>";
        }
    }

    // 5 · Limits.
    h += heading("5 · Scope and limitations") + "<ul class=\"small\">";
    for (const auto &l : r.value("limitations").toStringList())
        h += "<li>" + e(l) + "</li>";
    h += "</ul><hr><p class=\"small\">" + title + " · " + e(r.value("date").toString())
         + " · Generated by REKTify. Contains internal network details. Keep private.</p></body></html>";
    return h;
}
