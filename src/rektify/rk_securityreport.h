// Copied from REKTify (src/securityreport.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QHash>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>

#include "rk_checklist.h"
#include "rk_portscanner.h"

class Backend;
class RektifyFilePicker;
class Hub;
class Network;

// The system and network security report: REKTify's first page.
//
// run() works through a fixed list of steps, all as you and none of them
// touching anything outside private address ranges: this computer's own
// state (sockets, default route, SSH, Docker, Wi-Fi, IPv6), REKTify's
// hardening audit (without administrator rights unless you ask), device
// discovery and a service scan of the local network with nmap's TCP connect
// scan and "safe" scripts, and MAC vendors from the neighbour table. Then
// analyze() turns the facts into findings with severities, an inventory,
// what is already done right and a phased hardening plan.
//
// The last report is kept, 0600, in ~/.local/state/rektify/report.json so
// the page opens on it; it holds your network's layout, so it never leaves
// this computer unless you export it.
class SecurityReport : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString phase READ phase NOTIFY changed)
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
    Q_PROPERTY(QVariantMap report READ report NOTIFY changed)
    Q_PROPERTY(bool hasReport READ hasReport NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool nmapInstalled READ nmapInstalled NOTIFY changed)

public:
    // statePath: where the last report is kept (default ~/.local/state/rektify/report.json).
    SecurityReport(Backend *backend, Hub *hub, Network *network, PortScanner *scanner, RektifyFilePicker *picker,
                   const QString &statePath = {}, QObject *parent = nullptr);
    ~SecurityReport() override;

    bool running() const { return m_running; }
    QString phase() const { return m_phase; }
    QVariantList steps() const;
    QVariantMap report() const { return m_report; }
    bool hasReport() const { return !m_report.isEmpty(); }
    QString error() const { return m_error; }
    QString message() const { return m_message; }
    bool nmapInstalled() const;

    // privileged: also run the hardening audit and read the firewall as root
    // (one polkit prompt each, through REKTify's helper).
    Q_INVOKABLE void run(bool privileged = false);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void exportHtml();
    Q_INVOKABLE void exportPdf();
    Q_INVOKABLE void dismissMessage();

    // -- The pure part, for tests ------------------------------------------------

    struct Device {
        QString address, name, mac, vendor;
        bool self = false;
        bool gateway = false;
        QVector<PortScanner::Port> ports;
        QVariantList scripts;
    };
    struct Facts {
        QString date, hostname, selfAddress, subnet, gateway;
        bool nmap = true;            // nmap was there to find devices
        bool servicesScanned = false;
        bool privileged = false;
        QVector<Device> devices;
        QStringList publicIpv6;
        bool firewallKnown = false, firewallActive = false;
        QString firewallManager, firewallDefaultIn;
        bool sshdActive = false;
        bool socketsKnown = false;
        QStringList networkListeners;  // "tcp/8080", TCP listeners on a network address
        bool llmnr = false, mdns = false;
        bool dockerChecked = false;
        int dockerPublished = 0;
        QStringList dockerPublic;      // published past loopback
        QString wifiSsid, wifiSecurity;
        bool audited = false;
        int score = -1, checkCount = 0, passCount = 0;
        QVector<HubItem> system;       // open checklist items about this computer
    };
    static QVariantMap analyze(const Facts &facts);
    // A self-contained HTML document of the report, styled like a printed one.
    static QString html(const QVariantMap &report);

    // "aa:bb:cc:dd:ee:ff" -> the vendor in nmap-mac-prefixes, or "".
    static QString vendorFor(const QString &mac, const QHash<QString, QString> &table);
    static QHash<QString, QString> loadVendors(const QString &path);
    // `ip -j neigh` -> address -> MAC.
    static QHash<QString, QString> parseNeigh(const QByteArray &json);
    // `nmcli -t -f ACTIVE,SSID,SECURITY dev wifi` -> {ssid, security} of the active network.
    static QPair<QString, QString> parseNmcliWifi(const QString &text);
    // "1080, 4070, 55442–55445" from a list of ports.
    static QString portRanges(QVector<int> ports);


signals:
    void changed();

private:
    struct Step {
        QString id, label, state = "pending", note;
        std::function<void()> start;
    };
    void addStep(const QString &id, const QString &label, std::function<void()> start);
    void next();
    void finishStep(const QString &state = "done", const QString &note = {});
    void exec(const QString &program, const QStringList &args, int timeoutMs,
              std::function<void(bool ok, const QByteArray &out)> done);
    void waitForBackend(std::function<void()> done);
    void finish();
    void fail(const QString &message);
    void load();
    void save() const;
    void collectFromApp();
    void saveTo(const QString &title, const QString &name, std::function<QString(const QString &path)> write);
    QString statePath() const;

    Backend *m_backend;
    Hub *m_hub;
    Network *m_network;
    PortScanner *m_scanner;
    RektifyFilePicker *m_picker;

    bool m_running = false;
    bool m_privileged = false;
    int m_generation = 0;
    int m_current = -1;
    QVector<Step> m_steps;
    QString m_phase, m_error, m_message;
    QVariantMap m_report;
    QString m_statePath;
    Facts m_facts;
    QPointer<QProcess> m_proc;
    QMetaObject::Connection m_wait;
};
