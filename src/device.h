#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QThread>
#include <QWaitCondition>
#include <QColor>

class QDBusInterface;
class QDBusPendingCallWatcher;

// The leds as the controller takes them: wire index to colour.
using LedFrame = QMap<int, QRgb>;

// AlienFX APIv5, the per-key keyboard controller (0d62:babc on the x15),
// after the AlienFX plugin's apiv5.py: 64-byte feature reports with report id
// 0xCC. A colour change is a whole sequence, never a lone packet: skipping
// turn-on-set leaves the controller dark until a reboot.
namespace Apiv5 {

struct Packet {
    QByteArray report; // 64 bytes, report id first
    int settleMs = 0;  // how long the controller needs before the next
};

// The packets that paint `leds`. `teardown` stops a firmware effect first,
// which the first paint on a freshly opened controller must always do.
QList<Packet> paint(const LedFrame &leds, bool teardown);

} // namespace Apiv5

// Where keyboard frames go. Both kinds take frames from the lighting
// service's thread and drop stale ones, so a slow write never queues up
// animation frames behind it.
class KeyboardSink : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    // What it writes through, for the window ("hidraw /dev/hidraw3").
    virtual QString name() const = 0;
    // Shows `leds`. With `full`, every led is sent, not just the changed ones.
    virtual void show(const LedFrame &leds, bool full) = 0;

signals:
    // An empty message means writes are working again.
    void problem(const QString &message);
};

// Writes the controller's hidraw node directly. The AlienFX plugin's udev
// rule (60-omarchy-alienfx.rules) gives the logged-in user access to it.
class HidrawKeyboard : public KeyboardSink {
    Q_OBJECT

public:
    // The keyboard's hidraw node, found by Darfon's vendor id and its 0xCC
    // feature report, or empty.
    static QString find(const QString &sysClass = "/sys/class/hidraw");

    explicit HidrawKeyboard(const QString &node, QObject *parent = nullptr);
    ~HidrawKeyboard() override;

    QString name() const override { return "hidraw " + m_node; }
    void show(const LedFrame &leds, bool full) override;
    // Whether the node opens for writing.
    bool usable(QString *why = nullptr);

private:
    void run();

    QString m_node;
    QThread *m_thread = nullptr;
    QMutex m_mutex;
    QWaitCondition m_wake;
    LedFrame m_pending;
    bool m_hasPending = false;
    bool m_full = false;
    bool m_stop = false;
};

// Writes through the alienwarectl daemon (org.xyzlab.Alienware1 on the
// system bus), which holds the keyboard as root and asks polkit first.
class DbusKeyboard : public KeyboardSink {
    Q_OBJECT

public:
    explicit DbusKeyboard(QObject *parent = nullptr);
    ~DbusKeyboard() override;

    static bool available();
    QString name() const override { return "alienwarectl"; }
    void show(const LedFrame &leds, bool full) override;

private:
    void send();

    QDBusInterface *m_bus = nullptr;
    QDBusPendingCallWatcher *m_inFlight = nullptr;
    LedFrame m_shown;
    LedFrame m_pending;
    bool m_hasPending = false;
    bool m_full = false;
};
