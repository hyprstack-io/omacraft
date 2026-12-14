// Copied from REKTify (src/cvesource.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_cvesource.h"

#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

CveSource::CveSource(const QString &program, QObject *parent) : QObject(parent), m_program(program) {
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QByteArray out = m_process.readAllStandardOutput();
        const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
        if (status != QProcess::NormalExit) {
            m_error = "arch-audit stopped before it finished.";
        } else if (code != 0 && out.trimmed().isEmpty()) {
            m_error = err.isEmpty() ? QString("arch-audit failed (exit %1).").arg(code)
                                    : "arch-audit couldn't read the security tracker: " + err.left(300);
        } else {
            QString parseError;
            auto advisories = Sources::parseArchAudit(out, &parseError);
            m_error = parseError;
            if (parseError.isEmpty()) {
                m_advisories = advisories;
                m_fetchedAt = QDateTime::currentDateTime();
            }
        }
        emit changed();
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_error = "arch-audit is not installed (see PKGS-AUDIT-TOOL).";
            emit changed();
        }
    });
}

CveSource::~CveSource() {
    // A QProcess that dies with its owner waits for the process and emits finished
    // from its own destructor, after this object is half gone. Unhook first.
    disconnect(&m_process, nullptr, this, nullptr);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

bool CveSource::installed() const {
    return !QStandardPaths::findExecutable(m_program).isEmpty() || QFileInfo(m_program).isExecutable();
}

void CveSource::refresh() {
    if (loading())
        return;
    m_error.clear();
    m_process.start(m_program, {"--json"});
    m_process.closeWriteChannel();
    // The tracker feed is a download; don't wait on a stuck network forever.
    QTimer::singleShot(90000, &m_process, [this] {
        if (loading())
            m_process.kill();
    });
    emit changed();
}

int CveSource::cveCount() const {
    int n = 0;
    for (const auto &a : m_advisories)
        n += a.issues.size();
    return n;
}
