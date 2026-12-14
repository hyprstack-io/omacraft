// Copied from REKTify (src/hub.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "rk_checklist.h"
#include "rk_cvesource.h"
#include "rk_network.h"
#include "rk_portscanner.h"
#include "rk_rektifyclient.h"
#include "rk_wazuhsource.h"

class Backend;

// The combined auditing system: the hardening checks, rkhunter, Wazuh's configuration
// assessment and file integrity monitoring, the Arch security tracker, and
// REKTify's link and email scanners, as one checklist with one-click fixes.
//
// Fixes still run only through Backend and the root helper; the hub decides
// which fixes a finding needs and queues file restores behind them.
class Hub : public QObject {
    Q_OBJECT
    Q_PROPERTY(ChecklistModel *checklist READ checklist CONSTANT)
    Q_PROPERTY(RektifyClient *rektify READ rektify CONSTANT)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool wazuhInstalling READ wazuhInstalling NOTIFY changed)

public:
    // statePath keeps what you reviewed, accepted, and the link and email findings;
    // the defaults are ~/.config/rektify/wazuh.json and
    // ~/.local/state/rektify/hub.json.
    Hub(Backend *backend, const QString &wazuhConfig = {}, const QString &statePath = {},
        const QString &archAudit = "arch-audit", RektifyClient *rektify = nullptr, QObject *parent = nullptr);

    ChecklistModel *checklist() { return &m_model; }
    RektifyClient *rektify() { return m_rektify; }
    QVariantMap counts() const;
    QVariantList sources() const;
    int revision() const { return m_revision; }
    bool loading() const;
    bool wazuhInstalling() const { return m_wazuhInstall.isActive(); }
    // The network views feed the checklist too.
    void setNetwork(Network *network, PortScanner *scanner);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap details(const QString &key) const;
    // Every open finding the hub can fix, grouped by fix, for the one-click dialog.
    Q_INVOKABLE QVariantList plan() const;
    Q_INVOKABLE void applyPlan(const QStringList &checkIds, const QStringList &paths, bool baseline = false);
    Q_INVOKABLE void markReviewed(const QString &key);
    Q_INVOKABLE void reopen(const QString &key);
    Q_INVOKABLE void acceptFile(const QString &key);
    Q_INVOKABLE void dismiss(const QString &key);
    // Opt-in: runs `rektify-wazuh all` in a terminal window (it needs sudo and
    // Docker) and connects the checklist when it finishes. Returns an error.
    Q_INVOKABLE QString installWazuh();

    void rebuild();
    QString reportMarkdown() const;
    WazuhSource *wazuh() { return &m_wazuh; }
    CveSource *cves() { return &m_cves; }

signals:
    void changed();

private:
    void load();
    void save() const;
    void addScan(const QVariantMap &result);
    void addEmail(const QVariantMap &result);
    void afterBackend();

    Backend *m_backend;
    Network *m_network = nullptr;
    PortScanner *m_scanner = nullptr;
    QTimer m_wazuhInstall;
    int m_wazuhInstallTicks = 0;
    QDateTime m_wazuhInstallStarted;
    WazuhSource m_wazuh;
    CveSource m_cves;
    RektifyClient *m_rektify;
    ChecklistModel m_model;
    QHash<QString, ScaLink> m_scaMap;

    QString m_statePath;
    QHash<QString, QString> m_reviewed;
    QHash<QString, QString> m_accepted;
    QVector<HubItem> m_links;

    QStringList m_queuedRestores;
    bool m_queuedBaseline = false;
    RkhunterReport m_rkhunter;
    bool m_upgradeRan = false;
    int m_revision = 0;
};
