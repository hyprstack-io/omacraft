#pragma once

#include <QElapsedTimer>
#include <QLockFile>
#include <QObject>
#include <QTimer>
#include <memory>

#include "chassis.h"
#include "device.h"
#include "palette.h"
#include "store.h"

// The lighting service, `alienflare --daemon`: the one process that writes
// the keyboard. It renders the saved scene, follows the theme and the scene
// file live, runs the animations, and repaints after a resume or when
// another tool has painted over it. The window and OmaCraft only edit the
// scene, so the lights keep going with both closed.
class Driver : public QObject {
    Q_OBJECT

public:
    explicit Driver(QObject *parent = nullptr);

    // False when another service already holds the lock.
    bool start(QString *error);

private slots:
    void sleeping(bool going);

private:
    void connectKeyboard();
    void sceneChanged();
    void frame(bool full);
    void writeStatus();
    // The scene's colour for the chassis, or invalid for off.
    QColor chassisColor(const QVector<QColor> &keys) const;

    std::unique_ptr<QLockFile> m_lock;
    Store m_store;
    PaletteWatcher m_palette;
    Chassis m_chassis;
    std::unique_ptr<KeyboardSink> m_keyboard;
    DriverStatus m_status;
    QTimer m_tick;
    QTimer m_keepAlive;
    QElapsedTimer m_clock;
};
