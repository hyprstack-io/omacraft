#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>

class Plugins;

// What OmaDamn shows, gathered from what the rest of OmaCraft already knows:
// omacraft-doctor's checks, the plugin list OmaCraft keeps, the shell's
// journal, crash dumps, the caches OmaCraft writes and pacman's record of the
// package. Everything is read; nothing is changed. The parsers are static so
// the tests can feed them recorded output.
namespace Omadamn {

struct Check {
    QString section; // Needed, Optional
    QString level;   // ok, warn, fail
    QString text;
};

struct PluginRow {
    QString id;
    QString name;
    QString state;   // OmaCraft's own words: On, Off, Broken link…
    QString source;  // package, project, stash, or empty
    QString version;
    QString dir;
    QString linkTarget;
    bool installed = false;
    bool enabled = false;
    bool broken = false;
    bool knownToShell = false;
    int warnings = 0; // in the shell's journal over the scan window
};

struct Problem {
    QString owner;   // a plugin id, or "shell"
    QString subject; // the warning with line numbers taken out
    QString level;   // WARN, ERROR, CRIT, FATAL
    int count = 0;
    qint64 last = 0; // seconds since the epoch
    QStringList samples; // the newest few lines as they were logged
    bool ours = false;   // an OmaCraft plugin's
};

struct Event {
    qint64 time = 0;
    QString source; // the journal's identifier, or the plugin it names
    QString level;
    QString message;
};

struct Crash {
    qint64 time = 0;
    QString exe;
    int signal = 0;
};

struct CacheRow {
    QString name;
    QString path;
    qint64 bytes = 0;
    bool freeable = false; // rebuilt on its own when deleted
};

struct Snapshot {
    QString omacraftVersion;
    QString packageVersion;     // what pacman has installed, if any
    QDateTime installedAt;      // when pacman installed it
    QString host;
    QString themeName;
    QDateTime scannedAt;
    qint64 scanMs = 0;

    QList<Check> checks;
    QList<QPair<QString, QString>> machine; // the doctor's "This machine"
    QString verdict;                        // its last line
    bool doctorFound = false;

    QList<PluginRow> plugins;
    bool shellRunning = false;

    static constexpr int kDays = 14;
    QList<int> warningsPerDay; // kDays, oldest first
    QList<int> crashesPerDay;
    QList<Problem> problems;   // most frequent first
    QList<Event> events;       // newest first
    QList<Crash> crashes;      // newest first

    QList<CacheRow> caches;

    int helpersInstalled = 0;
    int helpersTotal = 0;

    // Sections still being read, by name: "doctor", "plugins", "journal", "crashes".
    QSet<QString> pending;

    int count(const QString &level) const;
    qint64 cacheBytes() const;
    qint64 freeableBytes() const;
    int pluginsOn() const;
    int pluginsBroken() const;
    // "fail", "warn" or "ok": the worst of the checks, broken plugins and
    // the plugins' own warnings.
    QString health() const;
};

struct DoctorReport {
    QList<Check> checks;
    QList<QPair<QString, QString>> machine;
    QString verdict;
};

class Scanner : public QObject {
    Q_OBJECT

public:
    // home and the doctor's path are for tests; runCommands false reads only
    // files, so nothing is asked of the system.
    explicit Scanner(const QString &home = {}, bool runCommands = true, QObject *parent = nullptr);

    const Snapshot &snapshot() const { return m_snapshot; }
    bool scanning() const { return !m_snapshot.pending.isEmpty(); }

    // Starts a fresh scan; changed() fires as each part arrives.
    void scan();

    // The parsers.
    static DoctorReport parseDoctor(const QByteArray &output);
    // journalctl -o short-unix lines from the shell. Counts warnings per day
    // ending today (now), groups them into problems, and keeps the newest
    // lines as events. ids are the plugins that are OmaCraft's.
    static void parseShellJournal(const QByteArray &output, qint64 now, const QSet<QString> &ids, Snapshot *into);
    // One journal line as an event, or false when it isn't one worth showing.
    static bool parseEvent(const QString &line, Event *event);
    // coredumpctl --json=short; only the shell's and OmaCraft's own crashes.
    static void parseCoredumps(const QByteArray &json, qint64 now, Snapshot *into);
    // A pacman local database desc file: version and install time.
    static void parsePacmanDesc(const QByteArray &desc, Snapshot *into);
    // What a warning is about, without its line numbers, and whose it is.
    static QString subjectOf(const QString &message, QString *owner);
    static QString stripAnsi(QString text);

    // Where omacraft-doctor is: beside this binary in the source tree, else on PATH.
    static QString doctorPath();

signals:
    void changed();

private:
    void readFiles();
    void finish(const QString &part);

    QString m_home;
    bool m_runCommands;
    Snapshot m_snapshot;
    Plugins *m_plugins = nullptr;
    qint64 m_started = 0;
    int m_generation = 0;
};

} // namespace Omadamn
