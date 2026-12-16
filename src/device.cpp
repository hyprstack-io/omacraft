#include "device.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace Apiv5 {

namespace {

constexpr char reportId = char(0xCC);
constexpr int reportLength = 64;
// A colour frame carries a 3-byte header and 4 bytes per led in its 63
// payload bytes, so 15 leds fit in one.
constexpr int ledsPerFrame = 15;

Packet packet(std::initializer_list<int> payload, int settleMs) {
    Packet p;
    p.report = QByteArray(reportLength, '\0');
    p.report[0] = reportId;
    int i = 1;
    for (int byte : payload)
        p.report[i++] = char(byte & 0xFF);
    p.settleMs = settleMs;
    return p;
}

// The pacing apiv5.py settled on: the reset needs a real pause or the
// keyboard goes dark, and colour frames are paced so none is dropped.
constexpr int resetSettle = 50;
constexpr int stepSettle = 10;
constexpr int frameSettle = 2;

} // namespace

QList<Packet> paint(const LedFrame &leds, bool teardown) {
    QList<Packet> out;
    if (teardown) {
        out << packet({0x80, 0x01, 0xFE, 0x00, 0x00, 0x01, 0x01, 0x01}, 0);
        out << packet({0x8B, 0x01, 0xFF}, stepSettle);
        out << packet({0x94}, resetSettle);
    }
    // Turn-on-set at full brightness: dimming is done to the colours, so the
    // preview and the keys agree.
    out << packet({0x83, 0x38, 0x9C, 0xFF}, stepSettle);

    QList<int> indices = leds.keys();
    for (int start = 0; start < indices.size(); start += ledsPerFrame) {
        Packet p = packet({0x8C, 0x02, 0x00}, frameSettle);
        int at = 4;
        for (int i = start; i < std::min<int>(start + ledsPerFrame, indices.size()); ++i) {
            const int index = indices[i];
            const QRgb rgb = leds.value(index);
            // The led index goes on the wire one higher than its real value.
            p.report[at++] = char(std::clamp(index + 1, 0, 255));
            p.report[at++] = char(qRed(rgb));
            p.report[at++] = char(qGreen(rgb));
            p.report[at++] = char(qBlue(rgb));
        }
        out << p;
    }
    out << packet({0x8C, 0x13}, stepSettle);
    out << packet({0x8B, 0x01, 0xFF}, stepSettle);
    return out;
}

} // namespace Apiv5

// --- hidraw ---

QString HidrawKeyboard::find(const QString &sysClass) {
    const auto nodes = QDir(sysClass).entryList({"hidraw*"}, QDir::Dirs | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &node : nodes) {
        QFile uevent(sysClass + "/" + node + "/device/uevent");
        if (!uevent.open(QIODevice::ReadOnly))
            continue;
        // HID_ID=0003:00000D62:0000BABC: bus, vendor, product.
        const QString text = QString::fromLatin1(uevent.readAll()).toUpper();
        if (!text.contains(":00000D62:"))
            continue;
        QFile descriptor(sysClass + "/" + node + "/device/report_descriptor");
        if (!descriptor.open(QIODevice::ReadOnly))
            continue;
        // A Report ID item (0x85) naming 0xCC marks the lighting interface;
        // Darfon's other nodes are the keys themselves.
        if (descriptor.readAll().contains(QByteArray("\x85\xCC", 2)))
            return "/dev/" + node;
    }
    return {};
}

HidrawKeyboard::HidrawKeyboard(const QString &node, QObject *parent) : KeyboardSink(parent), m_node(node) {
    m_thread = QThread::create([this] { run(); });
    m_thread->start();
}

HidrawKeyboard::~HidrawKeyboard() {
    {
        QMutexLocker lock(&m_mutex);
        m_stop = true;
        m_wake.wakeAll();
    }
    m_thread->wait();
    delete m_thread;
}

bool HidrawKeyboard::usable(QString *why) {
    const int fd = ::open(m_node.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        if (why)
            *why = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    ::close(fd);
    return true;
}

void HidrawKeyboard::show(const LedFrame &leds, bool full) {
    QMutexLocker lock(&m_mutex);
    m_pending = leds;
    m_hasPending = true;
    m_full = m_full || full;
    m_wake.wakeAll();
}

void HidrawKeyboard::run() {
    int fd = -1;
    LedFrame shown;
    QString lastProblem;
    auto report = [this, &lastProblem](const QString &message) {
        if (message != lastProblem) {
            lastProblem = message;
            QMetaObject::invokeMethod(this, [this, message] { emit problem(message); }, Qt::QueuedConnection);
        }
    };

    while (true) {
        LedFrame frame;
        bool full;
        {
            QMutexLocker lock(&m_mutex);
            while (!m_hasPending && !m_stop)
                m_wake.wait(&m_mutex);
            if (m_stop)
                break;
            frame = m_pending;
            full = m_full;
            m_hasPending = false;
            m_full = false;
        }

        // A fresh descriptor knows nothing of what the controller shows, so
        // its first paint tears down and sends everything.
        bool teardown = false;
        if (fd < 0) {
            fd = ::open(m_node.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
            if (fd < 0) {
                report(QString("Can't open %1: %2").arg(m_node, QString::fromLocal8Bit(std::strerror(errno))));
                QThread::msleep(1000);
                QMutexLocker lock(&m_mutex);
                if (!m_hasPending) {
                    m_pending = frame;
                    m_hasPending = true;
                    m_full = true;
                }
                continue;
            }
            teardown = true;
            full = true;
        }

        LedFrame changes;
        for (auto it = frame.constBegin(); it != frame.constEnd(); ++it)
            if (full || shown.value(it.key(), 0x1000000) != it.value())
                changes.insert(it.key(), it.value());
        if (changes.isEmpty())
            continue;

        bool failed = false;
        for (const auto &p : Apiv5::paint(changes, teardown)) {
            if (::ioctl(fd, HIDIOCSFEATURE(p.report.size()), p.report.constData()) < 0) {
                report(QString("Writing to %1 failed: %2").arg(m_node, QString::fromLocal8Bit(std::strerror(errno))));
                failed = true;
                break;
            }
            if (p.settleMs > 0)
                QThread::msleep(p.settleMs);
        }
        if (failed) {
            // After a suspend the controller comes back as a new device:
            // reopen and send everything.
            ::close(fd);
            fd = -1;
            shown.clear();
            QThread::msleep(500);
            QMutexLocker lock(&m_mutex);
            if (!m_hasPending) {
                m_pending = frame;
                m_hasPending = true;
                m_full = true;
            }
            continue;
        }
        for (auto it = changes.constBegin(); it != changes.constEnd(); ++it)
            shown.insert(it.key(), it.value());
        report({});
    }
    if (fd >= 0)
        ::close(fd);
}

// --- alienwarectl over D-Bus ---

namespace {
const char *busName = "org.xyzlab.Alienware1";
const char *objectPath = "/org/xyzlab/Alienware1";
} // namespace

DbusKeyboard::DbusKeyboard(QObject *parent) : KeyboardSink(parent) {
    m_bus = new QDBusInterface(busName, objectPath, busName, QDBusConnection::systemBus(), this);
    // An animation frame is worthless after a second; don't wait longer.
    m_bus->setTimeout(3000);
}

DbusKeyboard::~DbusKeyboard() = default;

bool DbusKeyboard::available() {
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    const auto registered = bus.interface()->isServiceRegistered(busName);
    if (registered.isValid() && registered.value())
        return true;
    // The service is D-Bus activatable, so it counts when it can be started.
    const auto activatable = bus.interface()->activatableServiceNames();
    return activatable.isValid() && activatable.value().contains(busName);
}

void DbusKeyboard::show(const LedFrame &leds, bool full) {
    m_pending = leds;
    m_hasPending = true;
    m_full = m_full || full;
    if (!m_inFlight)
        send();
}

void DbusKeyboard::send() {
    if (!m_hasPending)
        return;
    QStringList entries;
    for (auto it = m_pending.constBegin(); it != m_pending.constEnd(); ++it) {
        if (!m_full && m_shown.value(it.key(), 0x1000000) == it.value())
            continue;
        // The daemon takes wire indices 0 to 135.
        if (it.key() < 0 || it.key() > 135)
            continue;
        entries << QString("%1=%2").arg(it.key()).arg(it.value() & 0xFFFFFF, 6, 16, QChar('0'));
    }
    const LedFrame frame = m_pending;
    m_hasPending = false;
    m_full = false;
    if (entries.isEmpty())
        return;

    m_inFlight = new QDBusPendingCallWatcher(m_bus->asyncCall("SetKeyboardKeys", entries.join(',')), this);
    connect(m_inFlight, &QDBusPendingCallWatcher::finished, this, [this, frame](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<> reply = *call;
        call->deleteLater();
        m_inFlight = nullptr;
        if (reply.isError()) {
            QString message = reply.error().message();
            if (reply.error().type() == QDBusError::AccessDenied || message.contains("not authorized", Qt::CaseInsensitive))
                message = "polkit refused the keyboard write (" + message + "). It is only allowed from the active session.";
            emit problem("alienwarectl: " + message);
            m_shown.clear();
            if (!m_hasPending) {
                m_pending = frame;
                m_hasPending = true;
            }
            m_full = true;
            // Try again in a while rather than hammering a refusing daemon.
            QTimer::singleShot(2000, this, [this] {
                if (!m_inFlight)
                    send();
            });
            return;
        }
        for (auto it = frame.constBegin(); it != frame.constEnd(); ++it)
            m_shown.insert(it.key(), it.value());
        emit problem({});
        send();
    });
}
