// Copied from REKTify (src/isolation.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

// App isolation: which sandboxing tools this computer has (Firejail,
// bubblewrap, AppArmor, SELinux), the installed desktop apps and how each is
// confined now, and profiles generated for one of them.
class Isolation : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap tools READ tools NOTIFY changed)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)

public:
    // Directories are parameters so tests can use fixtures.
    explicit Isolation(const QStringList &applicationDirs = {}, QObject *parent = nullptr);

    QVariantMap tools() const;
    QVariantList apps() const { return m_apps; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap generate(const QVariantMap &options) const;
    // Writes a generated Firejail profile or bubblewrap launcher to its
    // place in your home. Anything outside those two places is refused.
    Q_INVOKABLE QString install(const QString &path, const QString &content);

signals:
    void changed();

private:
    QStringList m_dirs;
    QVariantList m_apps;
};
