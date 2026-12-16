#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantList>
#include <QVector>

#include "rk_checklist.h"

// Looks for open ports on this computer and on the local network, like a
// small nmap: discovers hosts, tries TCP connections (no root, no raw
// packets), reads what each service says first, and names it. With nmap
// installed it can hand over to `nmap -sT -sV` for version detection.
//
// It only scans private, loopback and link-local addresses: scanning
// machines you don't own can be illegal, and nothing here needs to.
class PortScanner : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString phase READ phase NOTIFY progressChanged)
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString lastTarget READ lastTarget NOTIFY changed)
    Q_PROPERTY(QStringList localNetworks READ localNetworks CONSTANT)
    Q_PROPERTY(bool nmapInstalled READ nmapInstalled NOTIFY changed)
    // nmap presets: [{id, label, detail, command, oneHost, group}], and the last one run.
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QString lastPreset READ lastPreset NOTIFY changed)
    // The "new devices" watch: {baselineAt, baselineCount, added: [..], gone: [..], recorded}.
    Q_PROPERTY(QVariantMap watch READ watch NOTIFY changed)

public:
    explicit PortScanner(QObject *parent = nullptr);
    ~PortScanner() override;

    bool running() const { return m_running; }
    double progress() const { return m_total > 0 ? double(m_done) / m_total : 0; }
    QString phase() const { return m_phase; }
    QVariantList hosts() const;
    QString error() const { return m_error; }
    QString lastTarget() const { return m_lastTarget; }
    QStringList localNetworks() const;
    bool nmapInstalled() const;

    // target: "self", "lan", or an address/CIDR. ports: "common", "wellknown",
    // "all" (one host only), or a list like "22,80,8000-8100".
    Q_INVOKABLE void scan(const QString &target, const QString &ports);
    Q_INVOKABLE void scanWithNmap(const QString &target);
    // Runs one of the presets (an id from `presets`) against "self", "lan" or
    // a private address/range. Results land in `hosts`, with script output.
    Q_INVOKABLE void runPreset(const QString &preset, const QString &target);
    // Makes the devices found by the last watch the baseline later watches
    // compare against.
    Q_INVOKABLE void acceptBaseline();
    QVariantList presets() const;
    QString lastPreset() const { return m_lastPreset; }
    QVariantMap watch() const { return m_watch; }
    Q_INVOKABLE void stop();

    QVector<HubItem> findings() const;

    struct Port {
        int port = 0;
        QString proto = "tcp";
        QString service, label, exposure, banner, product;
        bool plaintext = false;
        QVariantList scripts;  // [{id, output}] from NSE scripts
    };
    struct Host {
        QString address, name, mac, vendor;
        bool self = false;
        bool up = false;
        QVector<Port> ports;
        QVariantList scripts;  // host scripts, e.g. smb2-security-mode
    };
    // For tests: nmap's -oX output.
    static QVector<Host> parseNmapXml(const QByteArray &xml);
    // nmap's arguments for a preset (without targets and -oX), or empty with
    // an error. oneHost: the target is a single address.
    static QStringList presetArgs(const QString &preset, bool oneHost, QString *error);
    // The named targets: "self", "lan" and "gateway" (the router).
    static bool isTarget(const QString &target);
    // The router (the default route's gateway), or empty.
    static QString gatewayAddress();
    // The watch result: what's in `now` and not in `baseline`, and the reverse.
    static QVariantMap compareWatch(const QVariantMap &baseline, const QVector<Host> &now);
    // ~/.local/state/rektify/lan-baseline.json; tests point it elsewhere.
    void setBaselinePath(const QString &path) { m_baselinePath = path; }

signals:
    void changed();
    void progressChanged();
    void findingsChanged();

private:
    struct Job {
        QString host;
        int port;
        bool discovery;
    };
    void startJobs();
    void launch(const Job &job);
    void jobDone(const Job &job, bool open, bool alive, const QString &banner);
    void finishPhase();
    void fail(const QString &message);
    Host &host(const QString &address);
    QStringList selfAddresses() const;
    void mergeNmap(const QByteArray &xml);
    bool resolveTargets(const QString &target, QStringList *targets);
    QString baselinePath() const;
    void finishWatch();

    bool m_running = false;
    QString m_phase;
    QString m_error;
    QString m_lastTarget;
    QVector<int> m_ports;
    QVector<Job> m_queue;
    int m_inFlight = 0;
    int m_total = 0;
    int m_done = 0;
    int m_timeoutMs = 700;
    int m_generation = 0;
    QStringList m_discovering;
    QVector<Host> m_hosts;
    QSet<QString> m_selfAddresses;
    QProcess m_nmap;
    QString m_lastPreset;
    QVariantMap m_watch;
    QString m_baselinePath;
};
