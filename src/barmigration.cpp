#include "barmigration.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "proc.h"

namespace BarMigration {

namespace {

// shell.json is rewritten as text, so its layout, comments and key order stay
// as they were: only "id": "omabar16" values change.
bool renameInShellJson(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray before = file.readAll();
    file.close();
    static const QRegularExpression id(R"re(("id"\s*:\s*)"omabar16")re");
    QString text = QString::fromUtf8(before);
    text.replace(id, R"(\1"omacraft.bar")");
    const QByteArray after = text.toUtf8();
    if (after == before)
        return false;
    const QString backup = path + ".bak.omacraft-bar";
    if (!QFileInfo::exists(backup) && !QFile::copy(path, backup))
        return false;
    // The shell watches this file: write into it rather than rename over it.
    return Proc::writeInPlace(path, after);
}

// ~/.config/omarchy/omabar16 (themes, exports) becomes omacraft.bar, and the
// old name points at it for anything that still reads it.
bool moveDataFolder(const QString &omarchy) {
    const QString oldDir = omarchy + "/omabar16";
    const QString newDir = omarchy + "/omacraft.bar";
    const QFileInfo old(oldDir);
    if (!old.exists() || old.isSymLink() || QFileInfo::exists(newDir))
        return false;
    if (!QDir().rename(oldDir, newDir))
        return false;
    return QFile::link(newDir, oldDir);
}

bool shellUsesOldBar(const QString &path) {
    QFile file(path);
    static const QRegularExpression id(R"re("id"\s*:\s*"omabar16")re");
    return file.open(QIODevice::ReadOnly) && QString::fromUtf8(file.readAll()).contains(id);
}

// The old plugin: a link is dropped; a real folder is the user's install of
// the same code, so it goes to OmaCraft's stash rather than being deleted.
bool retireOldPlugin(const QString &home, const QString &omarchy) {
    const QString old = omarchy + "/plugins/omabar16";
    const QFileInfo info(old);
    if (info.isSymLink())
        return QFile::remove(old);
    if (!info.exists())
        return false;
    QString stash = home + "/.local/share/omacraft/stash/omabar16";
    if (QFileInfo::exists(stash))
        stash += "." + QString::number(QDateTime::currentSecsSinceEpoch());
    QDir().mkpath(QFileInfo(stash).absolutePath());
    return QDir().rename(old, stash);
}

}  // namespace

bool run(const QString &home, const QString &barSource) {
    const QString omarchy = home + "/.config/omarchy";
    const QFileInfo oldPlugin(omarchy + "/plugins/omabar16");
    const QFileInfo oldData(omarchy + "/omabar16");
    const bool pending = shellUsesOldBar(omarchy + "/shell.json") || oldPlugin.exists() || oldPlugin.isSymLink()
                         || (oldData.exists() && !oldData.isSymLink());
    // Switching shell.json over without the new bar's code would take the
    // bar away, so nothing happens until that code is there.
    if (!pending || !QFileInfo::exists(barSource + "/manifest.json"))
        return false;
    const QString newPlugin = omarchy + "/plugins/omacraft.bar";
    bool changed = false;
    if (!QFileInfo::exists(newPlugin) && !QFileInfo(newPlugin).isSymLink()) {
        QDir().mkpath(omarchy + "/plugins");
        changed |= QFile::link(barSource, newPlugin);
    }
    changed |= retireOldPlugin(home, omarchy);
    changed |= renameInShellJson(omarchy + "/shell.json");
    changed |= moveDataFolder(omarchy);
    return changed;
}

}  // namespace BarMigration
