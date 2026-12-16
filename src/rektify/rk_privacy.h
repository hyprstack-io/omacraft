#pragma once

#include <QObject>
#include <QProcess>
#include <QVariantMap>

class Backend;

// REKTify → Network → Privacy: a walkthrough for using the network without
// handing out who you are. Each step says what it protects against and what
// it doesn't, and nothing happens until you press its button:
//
//   1. Tor           install tor, switch on REKTify's client-only settings
//                    (rektify-helper tor-enable client), check the circuit.
//   2. proxychains4  a config in ~/.proxychains/ that sends an app through
//                    Tor with DNS resolved by Tor (no leak).
//   3. torsocks      the lighter way to torify one command.
//   4. MAC address   a different hardware address per network.
//   5. Browser       Tor Browser, which a proxied normal browser is not.
//   6. Leak checks   which DNS servers you use and whether Tor answers.
class Privacy : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap tools READ tools NOTIFY changed)
    Q_PROPERTY(bool torActive READ torActive NOTIFY changed)
    Q_PROPERTY(bool torConfigured READ torConfigured NOTIFY changed)
    Q_PROPERTY(bool socksOpen READ socksOpen NOTIFY changed)
    Q_PROPERTY(QString macMode READ macMode NOTIFY changed)
    Q_PROPERTY(QStringList nameservers READ nameservers NOTIFY changed)
    Q_PROPERTY(QString proxychainsPath READ proxychainsPath CONSTANT)
    Q_PROPERTY(bool proxychainsInstalled READ proxychainsInstalled NOTIFY changed)
    Q_PROPERTY(QVariantMap torCheck READ torCheck NOTIFY torCheckChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY torCheckChanged)
    Q_PROPERTY(QString message READ message NOTIFY changed)

public:
    explicit Privacy(Backend *backend, const QString &home = QString(), QObject *parent = nullptr);
    ~Privacy() override;

    QVariantMap tools() const { return m_tools; }
    bool torActive() const { return m_torActive; }
    bool torConfigured() const { return m_torConfigured; }
    bool socksOpen() const { return m_socksOpen; }
    QString macMode() const { return m_macMode; }
    QStringList nameservers() const { return m_nameservers; }
    QString proxychainsPath() const;
    bool proxychainsInstalled() const;
    QVariantMap torCheck() const { return m_torCheck; }
    bool checking() const { return m_check.state() != QProcess::NotRunning; }
    QString message() const { return m_message; }

    // proxychains4's config. Options: chain "strict" (default) or "dynamic",
    // proxyDns (default true), host (default 127.0.0.1) and port (9050).
    // Empty when an option isn't valid, so nothing can add a line.
    static QString proxychainsConfig(const QVariantMap &options);
    Q_INVOKABLE QString configFor(const QVariantMap &options) const { return proxychainsConfig(options); }
    // Writes ~/.proxychains/proxychains.conf (the old one kept as .bak).
    // Returns an error, or empty. Only text proxychainsConfig could make.
    Q_INVOKABLE QString installProxychains(const QString &content);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void installTool(const QString &name);
    Q_INVOKABLE void enableTor();
    Q_INVOKABLE void disableTor();
    Q_INVOKABLE void undoTor();
    Q_INVOKABLE void setMac(const QString &mode);
    Q_INVOKABLE void undoMac();
    Q_INVOKABLE void verifyTor();
    Q_INVOKABLE void openTorBrowser();

signals:
    void changed();
    void torCheckChanged();

private:
    void setMessage(const QString &text);
    QString writeProxychains(const QString &content);

    Backend *m_backend;
    QString m_home;
    QProcess m_check;
    QVariantMap m_tools;
    bool m_torActive = false;
    bool m_torConfigured = false;
    bool m_socksOpen = false;
    QString m_macMode;
    QStringList m_nameservers;
    QVariantMap m_torCheck;
    QString m_message;
};
