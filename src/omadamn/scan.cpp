#include "scan.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>

#include <algorithm>

#include "../plugins.h"
#include "../proc.h"

namespace Omadamn {

namespace {

constexpr qint64 kDay = 24 * 60 * 60;
constexpr int kKeptEvents = 200;
constexpr int kSamples = 6;

const QStringList kHelpers{"omacraft-login", "omacraft-iso", "omacraft-screensaver", "omacraft-bootsplash"};

qint64 dirBytes(const QString &path) {
    const QFileInfo info(path);
    if (!info.exists())
        return -1;
    if (info.isFile())
        return info.size();
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

int dayIndex(qint64 when, qint64 now) {
    // Days back from today, by local midnight: 0 is today.
    const QDate today = QDateTime::fromSecsSinceEpoch(now).date();
    const QDate day = QDateTime::fromSecsSinceEpoch(when).date();
    const qint64 back = day.daysTo(today);
    if (back < 0 || back >= Snapshot::kDays)
        return -1;
    return Snapshot::kDays - 1 - int(back);
}

} // namespace

// ------------------------------------------------------------------ Snapshot

int Snapshot::count(const QString &level) const {
    return int(std::count_if(checks.cbegin(), checks.cend(), [&](const Check &c) { return c.level == level; }));
}

qint64 Snapshot::cacheBytes() const {
    qint64 total = 0;
    for (const auto &row : caches)
        total += qMax<qint64>(0, row.bytes);
    return total;
}

qint64 Snapshot::freeableBytes() const {
    qint64 total = 0;
    for (const auto &row : caches)
        if (row.freeable)
            total += qMax<qint64>(0, row.bytes);
    return total;
}

int Snapshot::pluginsOn() const {
    return int(std::count_if(plugins.cbegin(), plugins.cend(), [](const PluginRow &p) { return p.enabled; }));
}

int Snapshot::pluginsBroken() const {
    return int(std::count_if(plugins.cbegin(), plugins.cend(), [](const PluginRow &p) { return p.broken; }));
}

QString Snapshot::health() const {
    if (count("fail") > 0 || pluginsBroken() > 0)
        return "fail";
    const bool noisy = std::any_of(problems.cbegin(), problems.cend(),
                                   [](const Problem &p) { return p.ours && p.level != "WARN"; });
    if (count("warn") > 0 || noisy || !crashes.isEmpty())
        return "warn";
    return "ok";
}

// ------------------------------------------------------------------ parsers

QString Scanner::stripAnsi(QString text) {
    static const QRegularExpression ansi(R"(\x1b\[[0-9;?]*[ -/]*[@-~])");
    return text.remove(ansi);
}

DoctorReport Scanner::parseDoctor(const QByteArray &output) {
    DoctorReport report;
    static const QRegularExpression check(R"(^\s*(ok|warn|fail)\s{2}(.+)$)");
    static const QRegularExpression info(R"(^  (\S.{0,11}?)\s{2,}(.*)$)");
    QString section;
    for (QString line : QString::fromUtf8(output).split('\n')) {
        line = stripAnsi(line);
        if (line.trimmed().isEmpty())
            continue;
        if (!line.startsWith(' ') && !line.startsWith("warn") && !line.startsWith("fail")) {
            // A heading, or the verdict that closes the report.
            if (line.startsWith("Ready") || line.startsWith("Not ready") || line.contains("problem"))
                report.verdict = line.trimmed();
            else
                section = line.trimmed();
            continue;
        }
        if (section == "This machine") {
            const auto match = info.match(line);
            if (match.hasMatch())
                report.machine.append({match.captured(1).trimmed(), match.captured(2).trimmed()});
            continue;
        }
        const auto match = check.match(line);
        if (match.hasMatch())
            report.checks.append({section, match.captured(1), match.captured(2).trimmed()});
    }
    return report;
}

QString Scanner::subjectOf(const QString &message, QString *owner) {
    // A plugin's folder, followed by a file in it or the end of the path.
    static const QRegularExpression plugin(R"(plugins/([A-Za-z0-9._-]+)(?:/|"|'|$|\s))");
    static const QRegularExpression path(R"((?:qs|file)://\S*?/plugins/([A-Za-z0-9._-]+)/)");
    static const QRegularExpression level(R"(^\s*(WARN|ERROR|CRIT|FATAL|INFO|DEBUG)\s*(\S+)?\s*:\s*)");
    static const QRegularExpression numbers(R"(\(0x[0-9a-fA-F]+\)|0x[0-9a-fA-F]+|\[-?\d+:-?\d+\]|:\d+:\d+|:\d+(?=[:\]\s]|$)|\b\d{2,}\b)");
    QString text = stripAnsi(message).trimmed();
    const auto found = plugin.match(text);
    // Quickshell's module scanner says this about every plugin in
    // ~/.config/omarchy/plugins, third-party ones too: it's the shell's
    // remark, not the plugin's fault.
    static const QRegularExpression scanner(R"(^(?:\S+\s+)?(?:quickshell\.qmlscanner:\s*)?Module path )");
    if (owner)
        *owner = found.hasMatch() && !scanner.match(text).hasMatch() ? found.captured(1) : QString("shell");
    text.remove(level);
    text.replace(path, "\\1/");
    text.replace(numbers, "");
    return text.simplified();
}

bool Scanner::parseEvent(const QString &raw, Event *event) {
    // "1795752466.693736 host ident[pid]: message"
    static const QRegularExpression line(R"(^(\d+)(?:\.\d+)?\s+\S+\s+([^\[:\s]+)(?:\[\d+\])?:\s?(.*)$)");
    static const QRegularExpression level(R"(^\s*(WARN|ERROR|CRIT|FATAL)\b)");
    const auto match = line.match(stripAnsi(raw));
    if (!match.hasMatch())
        return false;
    const QString message = match.captured(3);
    const auto severity = level.match(message);
    const QString source = match.captured(2);
    // The shell logs a lot of chatter; only its warnings and worse count.
    // OmaCraft's own lines are few, so they all do.
    if (!severity.hasMatch() && source != "omacraft")
        return false;
    QString owner;
    subjectOf(message, &owner);
    event->time = match.captured(1).toLongLong();
    event->source = owner == "shell" ? source : owner;
    event->level = severity.hasMatch() ? severity.captured(1) : QString("INFO");
    event->message = stripAnsi(message).trimmed();
    static const QRegularExpression prefix(R"(^(WARN|ERROR|CRIT|FATAL)\s*(\S+)?\s*:\s*)");
    event->message.remove(prefix);
    return true;
}

void Scanner::parseShellJournal(const QByteArray &output, qint64 now, const QSet<QString> &ids, Snapshot *into) {
    QList<int> perDay(Snapshot::kDays, 0);
    QHash<QString, Problem> problems;
    QList<Event> events;
    for (const QByteArray &raw : output.split('\n')) {
        Event event;
        if (!parseEvent(QString::fromUtf8(raw), &event))
            continue;
        if (event.level != "INFO") {
            const int day = dayIndex(event.time, now);
            if (day >= 0)
                ++perDay[day];
            QString owner;
            const QString subject = subjectOf(event.message, &owner);
            Problem &problem = problems[owner + "\n" + subject];
            if (problem.count == 0) {
                problem.owner = owner;
                problem.subject = subject;
                problem.level = event.level;
                problem.ours = ids.contains(owner);
            }
            ++problem.count;
            problem.last = qMax(problem.last, event.time);
            // The worst level it was logged at.
            static const QStringList order{"WARN", "ERROR", "CRIT", "FATAL"};
            if (order.indexOf(event.level) > order.indexOf(problem.level))
                problem.level = event.level;
            problem.samples.prepend(QDateTime::fromSecsSinceEpoch(event.time).toString("MM-dd HH:mm:ss  ") + event.message);
            if (problem.samples.size() > kSamples)
                problem.samples.removeLast();
        }
        events.prepend(event);
        if (events.size() > kKeptEvents)
            events.removeLast();
    }
    QList<Problem> sorted = problems.values();
    std::sort(sorted.begin(), sorted.end(), [](const Problem &a, const Problem &b) {
        // OmaCraft's first, then the most frequent, then the newest.
        if (a.ours != b.ours)
            return a.ours;
        if (a.count != b.count)
            return a.count > b.count;
        return a.last > b.last;
    });
    into->warningsPerDay = perDay;
    into->problems = sorted;
    into->events = events;
    for (PluginRow &row : into->plugins) {
        row.warnings = 0;
        for (const Problem &problem : sorted)
            if (problem.owner == row.id)
                row.warnings += problem.count;
    }
}

void Scanner::parseCoredumps(const QByteArray &json, qint64 now, Snapshot *into) {
    QList<int> perDay(Snapshot::kDays, 0);
    QList<Crash> crashes;
    static const QStringList ours{"omacraft", "quickshell", "qs", "omarchy-shell", "omasavr-screensaver"};
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        const QJsonObject object = value.toObject();
        const QString exe = object.value("exe").toString();
        if (!ours.contains(QFileInfo(exe).fileName()))
            continue;
        Crash crash;
        crash.time = qint64(object.value("time").toDouble() / 1000000.0);
        crash.exe = exe;
        crash.signal = object.value("sig").toInt();
        crashes.prepend(crash);
        const int day = dayIndex(crash.time, now);
        if (day >= 0)
            ++perDay[day];
    }
    std::sort(crashes.begin(), crashes.end(), [](const Crash &a, const Crash &b) { return a.time > b.time; });
    into->crashes = crashes;
    into->crashesPerDay = perDay;
}

void Scanner::parsePacmanDesc(const QByteArray &desc, Snapshot *into) {
    const QList<QByteArray> lines = desc.split('\n');
    for (int i = 0; i + 1 < lines.size(); ++i) {
        if (lines[i] == "%VERSION%")
            into->packageVersion = QString::fromUtf8(lines[i + 1]).trimmed();
        else if (lines[i] == "%INSTALLDATE%")
            into->installedAt = QDateTime::fromSecsSinceEpoch(lines[i + 1].trimmed().toLongLong());
    }
}

QString Scanner::doctorPath() {
    // In the source tree the binary is build/omacraft and the doctor bin/.
    const QString beside = QCoreApplication::applicationDirPath() + "/../bin/omacraft-doctor";
    if (QFileInfo(beside).isExecutable())
        return QFileInfo(beside).canonicalFilePath();
    return QStandardPaths::findExecutable("omacraft-doctor");
}

// ------------------------------------------------------------------ scanning

Scanner::Scanner(const QString &home, bool runCommands, QObject *parent)
    : QObject(parent), m_home(home.isEmpty() ? QDir::homePath() : home), m_runCommands(runCommands) {
    m_snapshot.warningsPerDay = QList<int>(Snapshot::kDays, 0);
    m_snapshot.crashesPerDay = QList<int>(Snapshot::kDays, 0);
}

void Scanner::finish(const QString &part) {
    m_snapshot.pending.remove(part);
    if (m_snapshot.pending.isEmpty())
        m_snapshot.scanMs = QDateTime::currentMSecsSinceEpoch() - m_started;
    emit changed();
}

void Scanner::readFiles() {
    Snapshot &s = m_snapshot;
    s.omacraftVersion = QCoreApplication::applicationVersion();
    s.host = QSysInfo::machineHostName();

    const QString state = qEnvironmentVariable("XDG_STATE_HOME", m_home + "/.local/state");
    QFile name(state + "/omarchy/current/theme.name");
    s.themeName = name.open(QIODevice::ReadOnly) ? QString::fromUtf8(name.readAll()).trimmed() : QString();

    s.packageVersion.clear();
    s.installedAt = {};
    const QStringList packages = QDir("/var/lib/pacman/local").entryList({"omacraft-[0-9]*"}, QDir::Dirs);
    if (!packages.isEmpty()) {
        QFile desc("/var/lib/pacman/local/" + packages.first() + "/desc");
        if (desc.open(QIODevice::ReadOnly))
            parsePacmanDesc(desc.readAll(), &s);
    }

    s.helpersTotal = int(kHelpers.size());
    s.helpersInstalled = int(std::count_if(kHelpers.cbegin(), kHelpers.cend(), [](const QString &helper) {
        return QFileInfo("/usr/lib/omacraft/" + helper).isExecutable();
    }));

    const QString cache = qEnvironmentVariable("XDG_CACHE_HOME", m_home + "/.cache");
    const QString data = qEnvironmentVariable("XDG_DATA_HOME", m_home + "/.local/share");
    const QList<CacheRow> rows{
        {"intro reels", cache + "/omacraft/intro", 0, true},
        {"store", cache + "/omacraft/market", 0, true},
        {"gnome-look", cache + "/omacraft/gnome-look", 0, true},
        {"cursor art", cache + "/omacraft/hyprcursor", 0, true},
        {"qml cache", cache + "/omacraft/qmlcache", 0, true},
        {"hyprskin", cache + "/hyprskin", 0, true},
        {"iso builds", cache + "/hyprbuildz", 0, true},
        {"backups", data + "/omacraft/backups", 0, false},
        {"restores", state + "/omacraft-backups", 0, false},
    };
    s.caches.clear();
    for (CacheRow row : rows) {
        row.bytes = dirBytes(row.path);
        if (row.bytes >= 0)
            s.caches << row;
    }
}

void Scanner::scan() {
    const int generation = ++m_generation;
    m_started = QDateTime::currentMSecsSinceEpoch();
    m_snapshot.scannedAt = QDateTime::currentDateTime();
    readFiles();

    // The plugins, as the Plugins page sees them.
    m_snapshot.pending = {"plugins"};
    if (!m_plugins) {
        m_plugins = new Plugins(m_home, m_runCommands, this);
        connect(m_plugins, &Plugins::changed, this, [this] {
            Snapshot &s = m_snapshot;
            // From the journal's problems, whichever of the two came first.
            QHash<QString, int> warnings;
            for (const Problem &problem : s.problems)
                warnings[problem.owner] += problem.count;
            s.plugins.clear();
            const QString packaged = Plugins::packagedDir();
            for (const QVariant &value : m_plugins->plugins()) {
                const QVariantMap p = value.toMap();
                PluginRow row;
                row.id = p.value("id").toString();
                row.name = p.value("name").toString();
                row.state = p.value("state").toString();
                row.version = p.value("version").toString();
                row.dir = p.value("dir").toString();
                row.linkTarget = p.value("linkTarget").toString();
                row.installed = p.value("installed").toBool();
                row.enabled = p.value("enabled").toBool();
                row.broken = p.value("linked").toBool() && !row.installed;
                row.knownToShell = p.value("known").toBool();
                row.warnings = warnings.value(row.id);
                if (row.linkTarget.startsWith(packaged))
                    row.source = "package";
                else if (p.value("stashed").toBool() && !row.installed)
                    row.source = "stash";
                else if (!row.linkTarget.isEmpty())
                    row.source = "project";
                else if (row.installed)
                    row.source = "local";
                s.plugins << row;
            }
            s.shellRunning = m_plugins->shellRunning();
            finish("plugins");
        });
    }
    m_plugins->refresh();

    if (!m_runCommands) {
        m_snapshot.pending.clear();
        emit changed();
        return;
    }

    m_snapshot.pending += {"doctor", "journal", "crashes"};

    const QString doctor = doctorPath();
    m_snapshot.doctorFound = !doctor.isEmpty();
    if (doctor.isEmpty()) {
        finish("doctor");
    } else {
        // Plain, so there's no title animation to read past.
        qputenv("OMACRAFT_DOCTOR_PLAIN", "1");
        Proc::run(this, doctor, {}, [this, generation](const Proc::Result &result) {
            if (generation != m_generation)
                return;
            const DoctorReport report = parseDoctor(result.out);
            m_snapshot.checks = report.checks;
            m_snapshot.machine = report.machine;
            m_snapshot.verdict = report.verdict;
            finish("doctor");
        }, 60000);
    }

    QSet<QString> ids;
    for (const auto &definition : Plugins::definitions())
        ids.insert(definition.id);
    Proc::run(this, "journalctl",
              {"--user", "-t", "omarchy-shell", "-t", "omacraft", "--since", QString("-%1d").arg(Snapshot::kDays),
               "-o", "short-unix", "--no-pager", "-q"},
              [this, generation, ids](const Proc::Result &result) {
        if (generation != m_generation)
            return;
        parseShellJournal(result.out, QDateTime::currentSecsSinceEpoch(), ids, &m_snapshot);
        finish("journal");
    }, 60000);

    Proc::run(this, "coredumpctl", {"--json=short", "--no-pager", "list", "--since", QString("-%1d").arg(Snapshot::kDays)},
              [this, generation](const Proc::Result &result) {
        if (generation != m_generation)
            return;
        // No dumps at all is an exit code, not a problem.
        parseCoredumps(result.out, QDateTime::currentSecsSinceEpoch(), &m_snapshot);
        finish("crashes");
    }, 30000);
}

} // namespace Omadamn
