#pragma once

#include <QColor>
#include <QObject>
#include <QProcess>

// The lid logo, power button and ring, through `alienwarectl rgb`, which
// writes the AW-ELC controller directly. The controller is slow and holds a
// colour, so only changes are sent, one command at a time, latest wins.
class Chassis : public QObject {
    Q_OBJECT

public:
    explicit Chassis(const QString &program = "alienwarectl", QObject *parent = nullptr);

    // An invalid colour turns the zones off.
    void show(const QColor &color);
    // Send the last colour again, after a resume.
    void refresh();

signals:
    // An empty message means it's working.
    void problem(const QString &message);

private:
    void send();

    QString m_program;
    QProcess m_process;
    QString m_shown;
    QString m_wanted;
};
