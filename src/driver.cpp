#include "driver.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include "effects.h"

Driver::Driver(QObject *parent) : QObject(parent) {
    // About 20 frames a second: what the controller sustains with a full
    // board of changes (each frame is a few paced feature reports).
    m_tick.setInterval(50);
    connect(&m_tick, &QTimer::timeout, this, [this] { frame(false); });

    // Repaint everything now and then, so a resume, a theme hook from another
    // lighting tool, or a controller reset doesn't leave the keys wrong.
    m_keepAlive.setInterval(15000);
    connect(&m_keepAlive, &QTimer::timeout, this, [this] { frame(true); });

    connect(&m_store, &Store::changed, this, &Driver::sceneChanged);
    connect(&m_palette, &PaletteWatcher::changed, this, [this] {
        frame(true);
        // The AlienFX plugin's theme hook repaints the keyboard after a theme
        // switch too; paint again once it has, so the scene wins.
        QTimer::singleShot(1500, this, [this] { frame(true); });
        QTimer::singleShot(4000, this, [this] { frame(true); });
    });
    connect(&m_chassis, &Chassis::problem, this, [this](const QString &message) {
        m_status.chassisError = message;
        writeStatus();
    });
    m_clock.start();
}

bool Driver::start(QString *error) {
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    m_lock = std::make_unique<QLockFile>((runtime.isEmpty() ? QDir::tempPath() : runtime) + "/alienflare.lock");
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100)) {
        qint64 pid = 0;
        QString host, app;
        m_lock->getLockInfo(&pid, &host, &app);
        if (error)
            *error = QString("The lighting service is already running (pid %1).").arg(pid);
        return false;
    }

    // After a suspend the keyboard forgets its colours; logind says when
    // the machine is back.
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1",
                                         "org.freedesktop.login1.Manager", "PrepareForSleep", this,
                                         SLOT(sleeping(bool)));

    m_status.pid = QCoreApplication::applicationPid();
    connectKeyboard();
    sceneChanged();
    m_keepAlive.start();
    return true;
}

void Driver::sleeping(bool going) {
    if (going)
        return;
    // The controllers take a moment to come back on the bus.
    QTimer::singleShot(1500, this, [this] { frame(true); });
    QTimer::singleShot(5000, this, [this] { frame(true); });
}

void Driver::connectKeyboard() {
    m_keyboard.reset();
    m_status.keyboard.clear();
    m_status.keyboardError.clear();

    const QString node = HidrawKeyboard::find();
    QString why;
    if (!node.isEmpty()) {
        auto hid = std::make_unique<HidrawKeyboard>(node);
        if (hid->usable(&why)) {
            m_keyboard = std::move(hid);
        } else {
            why = QString("%1 isn't writable (%2). The AlienFX plugin's udev rule grants it.").arg(node, why);
        }
    }
    if (!m_keyboard && DbusKeyboard::available())
        m_keyboard = std::make_unique<DbusKeyboard>();

    if (!m_keyboard) {
        m_status.keyboardError = node.isEmpty()
            ? "No AlienFX keyboard controller (0d62) was found, and the alienwarectl daemon isn't on the system bus."
            : why + " The alienwarectl daemon isn't on the system bus either.";
        writeStatus();
        // The keyboard may appear (or be granted) later: try again.
        QTimer::singleShot(10000, this, [this] {
            connectKeyboard();
            frame(true);
        });
        return;
    }
    m_status.keyboard = m_keyboard->name();
    connect(m_keyboard.get(), &KeyboardSink::problem, this, [this](const QString &message) {
        m_status.keyboardError = message;
        writeStatus();
    });
    writeStatus();
}

void Driver::sceneChanged() {
    const Scene &scene = m_store.scene();
    if (Effects::animated(scene)) {
        if (!m_tick.isActive())
            m_tick.start();
    } else {
        m_tick.stop();
    }
    frame(false);
}

void Driver::frame(bool full) {
    const Layout &layout = Layout::x15();
    const Scene &scene = m_store.scene();
    const auto colors = Effects::render(layout, scene, m_palette.palette(), m_clock.elapsed() / 1000.0);

    LedFrame leds;
    QVector<QColor> finished(colors.size());
    for (int i = 0; i < layout.keys().size(); ++i) {
        finished[i] = Effects::finish(colors[i], scene);
        for (int led : layout.keys()[i].leds)
            leds.insert(led, finished[i].rgb() & 0xFFFFFF);
    }
    if (m_keyboard)
        m_keyboard->show(leds, full);

    if (scene.chassis != "leave") {
        if (full)
            m_chassis.refresh();
        m_chassis.show(chassisColor(finished));
    }
}

QColor Driver::chassisColor(const QVector<QColor> &keys) const {
    const Scene &scene = m_store.scene();
    if (!scene.on || scene.chassis == "off")
        return {};
    if (scene.chassis == "keyboard") {
        // The keys' average, so the chassis carries the board's overall hue.
        double r = 0, g = 0, b = 0;
        int n = 0;
        for (int i = 0; i < keys.size(); ++i) {
            if (!Layout::x15().keys()[i].lit())
                continue;
            r += keys[i].redF();
            g += keys[i].greenF();
            b += keys[i].blueF();
            ++n;
        }
        if (n == 0)
            return {};
        // Quantise, so an animation doesn't spawn a command every frame.
        auto q = [](double v) { return std::round(v * 16) / 16; };
        return QColor::fromRgbF(q(r / n), q(g / n), q(b / n));
    }
    const auto slot = Effects::slotColors(scene, m_palette.palette());
    return Effects::finish(scene.chassis == "secondary" ? slot[1] : slot[0], scene);
}

void Driver::writeStatus() {
    m_status.write();
}
