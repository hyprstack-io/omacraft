#include "chassis.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

Chassis::Chassis(const QString &program, QObject *parent) : QObject(parent), m_program(program) {
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString wanted = m_process.property("wanted").toString();
        if (status == QProcess::NormalExit && code == 0) {
            m_shown = wanted;
            emit problem({});
        } else {
            // alienwarectl answers with {"ok":false,"error":…}.
            const auto json = QJsonDocument::fromJson(m_process.readAllStandardOutput()).object();
            QString message = json.value("error").toString();
            if (message.isEmpty())
                message = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
            emit problem("Chassis: " + (message.isEmpty() ? "alienwarectl failed" : message));
            // Don't retry the same colour in a loop; the next change tries.
            m_shown = wanted;
        }
        if (m_wanted != m_shown)
            send();
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_shown = m_wanted;
            emit problem("Chassis: alienwarectl isn't installed, so the logo and ring can't be lit.");
        }
    });
}

void Chassis::show(const QColor &color) {
    m_wanted = color.isValid() ? color.name().mid(1) : "off";
    if (m_wanted != m_shown && m_process.state() == QProcess::NotRunning)
        send();
}

void Chassis::refresh() {
    m_shown.clear();
    if (!m_wanted.isEmpty() && m_process.state() == QProcess::NotRunning)
        send();
}

void Chassis::send() {
    const QString wanted = m_wanted;
    m_process.setProperty("wanted", wanted);
    if (wanted == "off")
        m_process.start(m_program, {"rgb", "off"});
    else
        m_process.start(m_program, {"rgb", "set-all", wanted});
}
