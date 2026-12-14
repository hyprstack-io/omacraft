// Copied from REKTify (src/network.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "rk_checklist.h"
#include "rk_netparse.h"

class Backend;

// Captured packets for the traffic view, filtered by protocol.
class PacketModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY countChanged)

public:
    enum Role { TimeRole = Qt::UserRole + 1, ProtoRole, SrcRole, DstRole, LengthRole, InfoRole, PlaintextRole, DirectionRole };

    explicit PacketModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    void append(const Net::Packet &p);
    void clear();
    const QVector<Net::Packet> &all() const { return m_all; }
    int total() const { return m_all.size(); }

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void filterChanged();
    void countChanged();

private:
    bool visible(const Net::Packet &p) const;

    QVector<Net::Packet> m_all;
    QVector<int> m_rows;
    QString m_filter;
    double m_start = 0;
};

// Turns what the network views saw into checklist items: services listening
// beyond this computer, firewall gaps, DNS that isn't private, and
// unencrypted traffic.
namespace NetAudit {
QVector<HubItem> findings(const QVector<Net::Socket> &sockets, bool socketsComplete,
                          const Net::FirewallReport &firewall, const QHash<QString, int> &plaintextSeen);
}

// The network section: live traffic counters, connections and listening
// sockets (unprivileged, from ss and /proc), packet captures and the firewall
// dump (through the root helper), and rule generation.
class Network : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList listeners READ listeners NOTIFY socketsChanged)
    Q_PROPERTY(QVariantList connections READ connections NOTIFY socketsChanged)
    Q_PROPERTY(bool socketsComplete READ socketsComplete NOTIFY socketsChanged)
    Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY statsChanged)
    Q_PROPERTY(QVariantMap counters READ counters NOTIFY statsChanged)
    Q_PROPERTY(QStringList captureInterfaces READ captureInterfaces NOTIFY statsChanged)
    Q_PROPERTY(bool monitoring READ monitoring WRITE setMonitoring NOTIFY statsChanged)
    Q_PROPERTY(PacketModel *packets READ packets CONSTANT)
    Q_PROPERTY(QVariantMap protocolCounts READ protocolCounts NOTIFY packetsChanged)
    Q_PROPERTY(bool capturing READ capturing NOTIFY captureChanged)
    Q_PROPERTY(QVariantMap firewall READ firewall NOTIFY firewallChanged)
    Q_PROPERTY(QVariantList firewallRules READ firewallRules NOTIFY firewallChanged)
    Q_PROPERTY(QVariantMap tools READ tools NOTIFY toolsChanged)

public:
    // statePath keeps the last firewall dump; default ~/.local/state/rektify/network.json.
    explicit Network(Backend *backend, const QString &statePath = {}, QObject *parent = nullptr);
    ~Network() override;

    QVariantList listeners() const;
    QVariantList connections() const;
    bool socketsComplete() const { return m_socketsComplete; }
    QVariantList interfaces() const;
    QVariantMap counters() const { return m_counters; }
    QStringList captureInterfaces() const;
    bool monitoring() const { return m_timer.isActive(); }
    void setMonitoring(bool on);
    PacketModel *packets() { return &m_packets; }
    QVariantMap protocolCounts() const;
    bool capturing() const { return m_capturing; }
    QVariantMap firewall() const;
    QVariantList firewallRules() const;
    QVariantMap tools() const;

    Q_INVOKABLE void refreshSockets();
    Q_INVOKABLE void capture(const QString &iface, const QString &preset, int seconds);
    Q_INVOKABLE void clearPackets();
    Q_INVOKABLE void auditFirewall();
    Q_INVOKABLE void listAllListeners();
    Q_INVOKABLE QVariantMap generateFirewall(const QVariantList &rules) const;
    Q_INVOKABLE QVariantMap generateDns(const QVariantMap &options) const;
    // "blocked", "allowed" or "unknown" for inbound proto/port.
    Q_INVOKABLE QString verdict(const QString &proto, int port) const;

    QVector<HubItem> findings() const { return m_findings; }
    const Net::FirewallReport &firewallReport() const { return m_firewall; }
    void setSockets(const QVector<Net::Socket> &sockets, bool complete);
    void setFirewallSections(const QHash<QString, QString> &sections, const QString &when);

signals:
    void socketsChanged();
    void statsChanged();
    void packetsChanged();
    void captureChanged();
    void firewallChanged();
    void toolsChanged();
    void findingsChanged();

private:
    void sample();
    void rebuildFindings();
    void load();
    void save() const;

    Backend *m_backend;
    QString m_statePath;
    QTimer m_timer;
    QProcess m_ss;
    int m_tick = 0;

    QVector<Net::Socket> m_sockets;
    bool m_socketsComplete = false;
    QElapsedTimer m_completeAge;

    QHash<QString, Net::InterfaceCounters> m_lastDev;
    QHash<QString, QVector<double>> m_rxHistory, m_txHistory;
    QHash<QString, double> m_rxRate, m_txRate;
    QHash<QString, qint64> m_lastSnmp;
    QElapsedTimer m_lastSample;
    QVariantMap m_counters;

    PacketModel m_packets;
    bool m_capturing = false;

    QHash<QString, QString> m_sections;
    QHash<QString, QString> m_pendingSections;
    QString m_firewallAt;
    Net::FirewallReport m_firewall;

    QVector<HubItem> m_findings;
};
