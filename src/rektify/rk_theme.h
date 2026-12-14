// Copied from REKTify (src/theme.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

class RektifyTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    // Off: REKTify's own Gruvbox green. On: the current Omarchy theme's accent.
    Q_PROPERTY(bool followOmarchy READ followOmarchy WRITE setFollowOmarchy NOTIFY changed)

public:
    explicit RektifyTheme(const QString &currentDirectory = {}, QObject *parent = nullptr);

    static constexpr const char *brandAccent = "#b8bb26";

    QString accent() const { return m_follow ? m_accent : QString(brandAccent); }
    QString accentForeground() const;
    bool followOmarchy() const { return m_follow; }
    void setFollowOmarchy(bool follow);

    static QString readAccent(const QString &path);

signals:
    void changed();

private:
    void reload();

    QString m_directory;
    QString m_accent = "#FFD60A";
    bool m_follow = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
