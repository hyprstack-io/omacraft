#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "rk_idsengine.h"

class Backend;

// REKTify → Network → IDS. Two switches:
//
//   Network watch  `omacraft rektify-watch` as a user service: OmaCraft's
//                  sentinel plus Suricata's alerts, as notifications. Needs
//                  no administrator rights.
//   Suricata       omacraft-ids.service, turned on and off through
//                  rektify-helper (ids-enable IFACE / ids-disable).
//
// Suricata is in the AUR, not the repositories, so when it is missing the
// page offers to install it in a terminal with the user's AUR helper, where
// they can read the PKGBUILD first.
class Ids : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool suricataInstalled READ suricataInstalled NOTIFY changed)
    Q_PROPERTY(bool suricataUpdateInstalled READ suricataUpdateInstalled NOTIFY changed)
    Q_PROPERTY(QString aurHelper READ aurHelper NOTIFY changed)
    Q_PROPERTY(bool installing READ installing NOTIFY changed)
    Q_PROPERTY(bool helperReady READ helperReady NOTIFY changed)
    Q_PROPERTY(bool serviceActive READ serviceActive NOTIFY changed)
    Q_PROPERTY(bool serviceEnabled READ serviceEnabled NOTIFY changed)
    Q_PROPERTY(QString iface READ iface NOTIFY changed)
    Q_PROPERTY(QStringList interfaces READ interfaces NOTIFY changed)
    Q_PROPERTY(QString defaultIface READ defaultIface NOTIFY changed)
    Q_PROPERTY(QString rulesAt READ rulesAt NOTIFY changed)
    Q_PROPERTY(int ruleCount READ ruleCount NOTIFY changed)
    Q_PROPERTY(bool watchActive READ watchActive NOTIFY changed)
    Q_PROPERTY(QString suricataState READ suricataState NOTIFY changed)
    Q_PROPERTY(QVariantList alerts READ alerts NOTIFY alertsChanged)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY alertsChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QString message READ message NOTIFY changed)

public:
    Ids(Backend *backend, const QString &libDir, const IdsEngine::Paths &paths = IdsEngine::Paths::defaults(),
        QObject *parent = nullptr);

    bool suricataInstalled() const { return m_suricata; }
    bool suricataUpdateInstalled() const { return m_suricataUpdate; }
    QString aurHelper() const { return m_aurHelper; }
    bool installing() const { return m_installPoll.isActive(); }
    bool helperReady() const { return m_helperReady; }
    bool serviceActive() const { return m_serviceActive; }
    bool serviceEnabled() const { return m_serviceEnabled; }
    QString iface() const { return m_iface; }
    QStringList interfaces() const { return m_interfaces; }
    QString defaultIface() const { return m_defaultIface; }
    QString rulesAt() const { return m_rulesAt; }
    int ruleCount() const { return m_ruleCount; }
    bool watchActive() const { return m_watchActive; }
    QString suricataState() const;
    QVariantList alerts() const { return m_alerts; }
    QVariantMap counts() const { return m_counts; }
    QVariantMap settings() const { return m_settings; }
    QString message() const { return m_message; }

    // "yay -S --needed suricata"; empty without an AUR helper.
    static QString installCommand(const QString &aurHelper);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setMonitoring(bool on);
    Q_INVOKABLE void enableSuricata(const QString &iface);
    Q_INVOKABLE void disableSuricata();
    Q_INVOKABLE void updateRules();
    Q_INVOKABLE void undoSuricata();
    Q_INVOKABLE void installSuricata();
    Q_INVOKABLE void testAlert();
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void clearAlerts();

signals:
    void changed();
    void alertsChanged();
    void settingsChanged();

private:
    void loadAlerts();
    void setMessage(const QString &text);

    Backend *m_backend;
    QString m_libDir;
    IdsEngine::Paths m_paths;
    QFileSystemWatcher m_watcher;
    QTimer m_installPoll;
    QTimer m_reload;
    int m_installTicks = 0;

    bool m_suricata = false;
    bool m_suricataUpdate = false;
    QString m_aurHelper;
    bool m_helperReady = false;
    bool m_serviceActive = false;
    bool m_serviceEnabled = false;
    QString m_iface;
    QStringList m_interfaces;
    QString m_defaultIface;
    QString m_rulesAt;
    int m_ruleCount = 0;
    bool m_watchActive = false;
    QVariantList m_alerts;
    QVariantMap m_counts;
    QVariantMap m_settings;
    QString m_message;
};
