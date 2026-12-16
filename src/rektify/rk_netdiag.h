#pragma once

#include <QObject>
#include <QProcess>
#include <QVariantList>
#include <QVariantMap>

// REKTify → Network → Port scan → "Network health": a troubleshooting run
// that walks outwards from this computer and stops guessing where the
// problem is. Each step is an ordinary unprivileged command:
//
//   link      is a card connected, with an address (ip -j addr)
//   gateway   does the router answer (ping)
//   internet  does an address on the internet answer (ping 9.9.9.9)
//   dns       do names resolve (getent ahosts archlinux.org)
//   portal    is a captive portal in the way (Arch's NetworkManager check)
//   mtu       the path MTU to the internet (tracepath -n)
class NetDiag : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString verdict READ verdict NOTIFY changed)

public:
    explicit NetDiag(QObject *parent = nullptr);
    ~NetDiag() override;

    QVariantList steps() const { return m_steps; }
    bool running() const { return m_index >= 0; }
    QString verdict() const { return m_verdict; }

    // ping's summary: {sent, received, loss (percent), avgMs}; avgMs only
    // when something answered. Empty when ping said nothing useful.
    static QVariantMap parsePing(const QString &text);
    // tracepath's path MTU (the Resume line, or the last pmtu seen), or -1.
    static int parseTracepathPmtu(const QString &text);

    Q_INVOKABLE void run();
    Q_INVOKABLE void cancel();

signals:
    void changed();

private:
    void next();
    void finishStep(const QString &status, const QString &detail);

    QProcess m_proc;
    QVariantList m_steps;
    int m_index = -1;
    QString m_gateway;
    QString m_verdict;
};
