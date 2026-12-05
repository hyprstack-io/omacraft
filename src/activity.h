#pragma once

#include <QObject>
#include <QString>

// What the window is busy applying or saving, for its preloader. Pages call
// activity.working("Applying the bar") from their Apply and Save buttons;
// the window shows the preloader with that line under the cube.
class Activity : public QObject {
    Q_OBJECT

public:
    explicit Activity(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void working(const QString &label) {
        m_count += 1;
        emit started(label);
    }
    // How many times it was asked, for tests.
    int count() const { return m_count; }

signals:
    void started(const QString &label);

private:
    int m_count = 0;
};
