// Copied from REKTify (src/cvesource.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>

#include "rk_sources.h"

// Installed packages with known vulnerabilities, from the Arch Linux security
// tracker via `arch-audit --json`. Runs as the user; arch-audit only reads the
// local package database and downloads the tracker's public feed.
class CveSource : public QObject {
    Q_OBJECT

public:
    explicit CveSource(const QString &program = "arch-audit", QObject *parent = nullptr);
    ~CveSource() override;

    void refresh();

    bool installed() const;
    bool loading() const { return m_process.state() != QProcess::NotRunning; }
    QString error() const { return m_error; }
    QDateTime fetchedAt() const { return m_fetchedAt; }
    const QVector<Advisory> &advisories() const { return m_advisories; }
    int cveCount() const;

signals:
    void changed();

private:
    QString m_program;
    QProcess m_process;
    QString m_error;
    QDateTime m_fetchedAt;
    QVector<Advisory> m_advisories;
};
