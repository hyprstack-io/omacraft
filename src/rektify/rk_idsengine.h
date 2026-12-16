#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <optional>

// REKTify's network monitoring. Two engines feed one alert stream:
//
//   suricata  Suricata's alerts, read from the eve.json that
//             omacraft-ids.service writes (Emerging Threats Open rules).
//   sentinel  OmaCraft's own detectors, which need no administrator rights:
//             ARP spoofing of the router, new devices, new ports open to the
//             network, a card switched to promiscuous mode, the router or DNS
//             servers changing, and port scans seen in the firewall's log.
//
// The detectors are pure functions of text and time, so each is testable
// from fixtures. Watch runs them on a timer (`omacraft rektify-watch`, a user
// service), writes every alert to a log only you can read, and passes the
// ones at or above your notify level through AlertGate to a notifier.
namespace IdsEngine {

struct Alert {
    QDateTime time;
    QString severity;  // critical, high, medium, low
    QString engine;    // suricata, sentinel
    QString title;
    QString detail;
    QString src;
    QString dst;
    QString key;       // what counts as "the same alert" for de-duplication

    QVariantMap toMap() const;
    static Alert fromMap(const QVariantMap &map);
};

int severityRank(const QString &severity);

// One eve.json line; only event_type "alert". Suricata severity 1 is
// critical, 2 high, 3 medium, anything else low.
std::optional<Alert> parseEve(const QByteArray &line);

struct ArpEntry {
    QString ip;
    QString mac;
    QString iface;
};
// /proc/net/arp, complete entries only (flags 0x2).
QList<ArpEntry> parseArp(const QString &text);
// The default route's gateway from /proc/net/route, as dotted IPv4.
QString defaultGateway(const QString &procNetRoute);
// The router's IP answering with a different card, or the router's card
// claimed by another IP: critical. A card never seen before: low, and it is
// added to *known.
QList<Alert> arpAlerts(const QList<ArpEntry> &prev, const QList<ArpEntry> &cur, const QString &gateway,
                       QSet<QString> *known, const QDateTime &now);

struct Listener {
    QString proto;
    QString address;
    int port = 0;
    bool loopback = false;
    QString key() const { return proto + " " + address + ":" + QString::number(port); }
};
// TCP listeners (state 0A) from /proc/net/tcp or tcp6.
QList<Listener> parseProcNet(const QString &text, const QString &proto);
// A port that wasn't listening before and is reachable from the network.
QList<Alert> listenerAlerts(const QList<Listener> &prev, const QList<Listener> &cur, const QDateTime &now);

struct FwDrop {
    QString src;
    QString dst;
    QString proto;
    int dport = 0;
};
// A firewall log line (ufw, iptables or nftables "log"): SRC=, DPT= and an
// inbound interface. Anything else is not a drop someone sent us.
std::optional<FwDrop> parseKernelDrop(const QString &line);

// 15 different ports from one address inside a minute is a port scan; each
// address is reported once per 10 minutes.
class ScanDetector {
public:
    std::optional<Alert> add(const FwDrop &drop, const QDateTime &now);
    int tracked() const { return int(m_seen.size() + m_reported.size()); }

private:
    QHash<QString, QList<QPair<QDateTime, int>>> m_seen;
    QHash<QString, QDateTime> m_reported;
};

// Keeps notifications useful during a flood: the same key at most once per
// 10 minutes, and at most six a minute. What it holds back is counted, for
// one summary notification.
class AlertGate {
public:
    bool allow(const Alert &alert, const QDateTime &now);
    int takeSuppressed();
    int tracked() const { return int(m_lastByKey.size()); }

private:
    QHash<QString, QDateTime> m_lastByKey;
    QList<QDateTime> m_recent;
    int m_suppressed = 0;
};

// Where everything is; tests put all of it in a temporary folder.
struct Paths {
    QString arp = "/proc/net/arp";
    QString route = "/proc/net/route";
    QString tcp = "/proc/net/tcp";
    QString tcp6 = "/proc/net/tcp6";
    QString sysNet = "/sys/class/net";
    QString resolv = "/run/systemd/resolve/resolv.conf";
    QString eve = "/var/log/omacraft-ids/eve.json";
    QString alertLog;   // ~/.local/state/omacraft/rektify/ids-alerts.jsonl
    QString state;      // ~/.local/state/omacraft/rektify/ids-watch.json
    QString settings;   // ~/.config/omacraft/rektify-ids.json

    static Paths defaults();
    static Paths under(const QString &root);
};

// The settings the IDS page writes and the watcher follows.
QVariantMap defaultSettings();
QVariantMap readSettings(const QString &path);
bool writeSettings(const QString &path, const QVariantMap &settings);

// Newest first, at most max.
QList<Alert> readAlertLog(const QString &path, int max);
bool appendAlerts(const QString &path, const QList<Alert> &alerts);

class Watch : public QObject {
    Q_OBJECT
public:
    using Notifier = std::function<void(const Alert &)>;
    Watch(const Paths &paths, Notifier notify, QObject *parent = nullptr);
    ~Watch() override;

    // Follows the kernel log for firewall drops (journalctl -k -f).
    void setUseKernelLog(bool use) { m_useKernelLog = use; }
    // Starts the 2-second timer and the kernel log.
    void start();
    // One pass over every source. Public for tests.
    void tick(const QDateTime &now);
    void feedKernelLine(const QString &line, const QDateTime &now);

private:
    void report(QList<Alert> alerts);
    void readEve();
    void saveState() const;

    Paths m_paths;
    Notifier m_notify;
    QVariantMap m_settings;
    AlertGate m_gate;
    ScanDetector m_scans;
    QTimer m_timer;
    QTimer m_summary;
    QProcess m_kernel;
    QByteArray m_kernelBuffer;
    bool m_useKernelLog = true;
    bool m_primed = false;
    QList<ArpEntry> m_arp;
    QSet<QString> m_known;
    QString m_gateway;
    QList<Listener> m_listeners;
    QSet<QString> m_promisc;
    QString m_dns;
    qint64 m_eveInode = -1;
    qint64 m_eveOffset = 0;
    QByteArray m_eveBuffer;
    QDateTime m_now;
    QList<Alert> m_pending;
};

// Shows an alert as a desktop notification (notify-send; critical and high
// are urgent). Clicking "Open" opens REKTify's IDS tab (`omacraft rektify ids`).
void notifyDesktop(const Alert &alert);
void notifySummary(int count);

}  // namespace IdsEngine
