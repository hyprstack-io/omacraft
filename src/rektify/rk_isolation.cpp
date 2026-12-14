// Copied from REKTify (src/isolation.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_isolation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

#include "rk_rulegen.h"

namespace {

QString findTool(const QString &name) {
    QString path = QStandardPaths::findExecutable(name);
    if (path.isEmpty())
        path = QStandardPaths::findExecutable(name, {"/usr/bin", "/usr/sbin"});
    return path;
}

QString readLine(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine()).trimmed() : QString();
}

// The program a .desktop Exec= line starts, without arguments or wrappers.
QString execProgram(const QString &exec) {
    QStringList parts = exec.split(' ', Qt::SkipEmptyParts);
    while (!parts.isEmpty() && (parts.first() == "env" || parts.first().contains('=') || parts.first() == "firejail"))
        parts.removeFirst();
    QString prog = parts.value(0);
    prog.remove('"');
    if (prog.isEmpty() || prog.startsWith('%'))
        return {};
    const QString resolved = prog.startsWith('/') ? prog : QStandardPaths::findExecutable(prog);
    return resolved.isEmpty() ? QString() : QFileInfo(resolved).canonicalFilePath();
}

// The [Desktop Entry] group of a .desktop file. (QSettings would split
// values at commas.)
QHash<QString, QString> desktopEntry(const QString &path) {
    QHash<QString, QString> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    bool inEntry = false;
    for (const auto &raw : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) {
            inEntry = line == "[Desktop Entry]";
            continue;
        }
        const qsizetype eq = line.indexOf('=');
        if (inEntry && eq > 0 && !line.startsWith('#'))
            out.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return out;
}

}  // namespace

Isolation::Isolation(const QStringList &applicationDirs, QObject *parent) : QObject(parent), m_dirs(applicationDirs) {
    if (m_dirs.isEmpty())
        m_dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    refresh();
}

QVariantMap Isolation::tools() const {
    const QString apparmor = readLine("/sys/module/apparmor/parameters/enabled");
    const bool selinux = QFileInfo::exists("/sys/fs/selinux/enforce");
    return {{"firejail", !findTool("firejail").isEmpty()},
            {"bwrap", !findTool("bwrap").isEmpty()},
            {"apparmorTools", !findTool("apparmor_parser").isEmpty()},
            {"apparmorEnabled", apparmor == "Y"},
            {"selinuxEnabled", selinux},
            {"selinuxEnforcing", selinux && readLine("/sys/fs/selinux/enforce") == "1"},
            {"firejailProfiles", QDir("/etc/firejail").entryList({"*.profile"}).size()}};
}

void Isolation::refresh() {
    QHash<QString, QVariantMap> byExec;
    const QString home = QDir::homePath();
    for (const auto &dir : m_dirs) {
        for (const auto &entry : QDir(dir).entryInfoList({"*.desktop"}, QDir::Files)) {
            const auto d = desktopEntry(entry.filePath());
            if (d.value("NoDisplay") == "true" || d.value("Hidden") == "true" || d.value("Type") != "Application")
                continue;
            const QString rawExec = d.value("Exec");
            const QString exec = execProgram(rawExec);
            if (exec.isEmpty() || byExec.contains(exec))
                continue;
            const QString base = QFileInfo(exec).fileName();
            QString name = d.value("Name");
            if (name.isEmpty())
                name = base;
            const QString slug = QString(base).replace(QRegularExpression("[^A-Za-z0-9._+-]"), "-");
            byExec.insert(exec, QVariantMap{
                {"name", name}, {"exec", exec}, {"slug", slug}, {"icon", d.value("Icon")},
                {"desktop", entry.filePath()}, {"launchedWithFirejail", rawExec.contains("firejail")},
                {"firejailShipped", QFileInfo::exists("/etc/firejail/" + base + ".profile")},
                {"firejailMine", QFileInfo::exists(home + "/.config/firejail/" + slug + ".profile")},
                {"bwrapMine", QFileInfo::exists(home + "/.local/bin/" + slug + "-sandboxed")},
                {"apparmorMine", QFileInfo::exists("/etc/apparmor.d/rektify." + slug)},
                {"categories", d.value("Categories")}});
        }
    }
    QVariantList apps;
    for (const auto &v : byExec)
        apps << v;
    std::sort(apps.begin(), apps.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["name"].toString().localeAwareCompare(b.toMap()["name"].toString()) < 0;
    });
    m_apps = apps;
    emit changed();
}

QVariantMap Isolation::generate(const QVariantMap &options) const {
    const auto o = RuleGen::sandbox(RuleGen::Sandbox::fromMap(options));
    return {{"error", o.error}, {"files", o.files}};
}

QString Isolation::install(const QString &path, const QString &content) {
    // Only the two per-user places the generator writes to.
    static const QRegularExpression allowed(R"(^~/(\.config/firejail/[A-Za-z0-9._+-]+\.profile|\.local/bin/[A-Za-z0-9._+-]+-sandboxed)$)");
    if (!allowed.match(path).hasMatch())
        return "REKTify only writes Firejail profiles and bubblewrap launchers into your home; copy the rest.";
    const QString target = QDir::homePath() + path.mid(1);
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFileInfo(target).isSymLink())
        return target + " is a symlink; not overwriting it.";
    if (QFileInfo::exists(target)) {
        // Keep what was there.
        QFile::remove(target + ".bak");
        QFile::copy(target, target + ".bak");
    }
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(content.toUtf8()) < 0 || !file.commit())
        return "Couldn't write " + target + ": " + file.errorString();
    const bool script = path.endsWith("-sandboxed");
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | (script ? QFileDevice::ExeOwner : QFileDevice::Permissions()));
    refresh();
    return {};
}
