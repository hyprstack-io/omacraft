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
    // What REKTify would suggest for an app, by its name, desktop id and
    // categories: {network, gui, audio, gpu, dbus, home, writable, readable,
    // reason}. The page shows these as suggestions; nothing is set for you.
    // Unknown apps get the most careful one.
    static QVariantMap suggest(const QString &name, const QString &slug, const QString &categories);
    Q_INVOKABLE QVariantMap suggestion(const QString &name, const QString &slug, const QString &categories) const {
        return suggest(name, slug, categories);
    }

signals:
    void changed();

private:
    QStringList m_dirs;
    QVariantList m_apps;
};
