// OmaDamn: the screen it draws on, the parsers that read the doctor, the
// journal and the crash list, and the painted dashboard itself, at full size
// and too small. Nothing here asks the real system for anything.

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "omadamn/dashboard.h"
#include "omadamn/opener.h"
#include "omadamn/scan.h"
#include "omadamn/screen.h"
#include "omadamn/view.h"

using namespace Omadamn;

namespace {

void put(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

const QByteArray kDoctor = R"(OmaCraft Doctor

Needed
  ok  Arch-based system
  ok  Hyprland 0.57.2
  ok  Omarchy shell (4.0.0.alpha)
warn  Root helpers missing (omacraft-iso): Login needs the package's
fail  Quickshell is not installed

Optional
  ok  plymouth (Boot Splash)
warn  rofi is not installed (ROFIoma)

This machine
  OmaCraft     omacraft 0.3.0-1
  Kernel       7.2.15-2-omarchy
  Qt           qt6-base 6.12.0-5
  Shell        quickshell 0.3.2.r7.g2b4501a-11

Not ready: 1 problem(s), 2 warning(s).
)";

// A day's worth of the shell's journal, as journalctl -o short-unix prints it.
QByteArray journal(qint64 now) {
    const QByteArray today = QByteArray::number(now - 60);
    const QByteArray yesterday = QByteArray::number(now - 86400 - 60);
    return today + ".1 oma omarchy-shell[1]:   WARN scene: qs:///home/u/.config/omarchy/plugins/omacraft.lock/Service.qml[12:-1]: TypeError: x is null\n"
           + today + ".2 oma omarchy-shell[1]:   WARN scene: qs:///home/u/.config/omarchy/plugins/omacraft.lock/Service.qml[40:-1]: TypeError: x is null\n"
           + yesterday + ".3 oma omarchy-shell[1]:   WARN: Qt.atob(string): This method is deprecated.\n"
           + today + ".4 oma omarchy-shell[1]: quickshell.service.pam.subprocess: Starting pam session\n"
           + today + ".5 oma omarchy-shell[1]:  ERROR qml: qs:///x/plugins/nertwork.drawer/Panel.qml:3:5: boom\n"
           + today + ".6 oma omacraft[9]: hyprbuildz: couldn't save the log\n";
}

Snapshot sample() {
    Snapshot s;
    s.omacraftVersion = "0.3.0";
    s.host = "oma";
    s.themeName = "hyprskin";
    s.scannedAt = QDateTime::currentDateTime();
    s.installedAt = QDateTime::currentDateTime().addDays(-11);
    s.packageVersion = "0.3.0-1";
    s.doctorFound = true;
    const DoctorReport report = Scanner::parseDoctor(kDoctor);
    s.checks = report.checks;
    s.machine = report.machine;
    s.verdict = report.verdict;
    s.shellRunning = true;
    for (const QString &id : {"omacraft.bar", "omacraft.studio", "omacraft.lock", "omacraft.burn", "omacraft.hyprvyzr"}) {
        PluginRow row;
        row.id = id;
        row.name = id;
        row.installed = id != "omacraft.burn";
        row.enabled = row.installed && id != "omacraft.hyprvyzr";
        row.broken = id == "omacraft.burn";
        row.state = row.broken ? "Broken link" : row.enabled ? "On" : "Off";
        row.source = "package";
        s.plugins << row;
    }
    s.warningsPerDay = QList<int>(Snapshot::kDays, 0);
    s.crashesPerDay = QList<int>(Snapshot::kDays, 0);
    Scanner::parseShellJournal(journal(QDateTime::currentSecsSinceEpoch()), QDateTime::currentSecsSinceEpoch(),
                               {"omacraft.lock", "omacraft.studio"}, &s);
    s.caches = {{"intro reels", "/c/intro", 150 << 20, true}, {"backups", "/d/backups", 22 << 20, false}};
    s.helpersInstalled = 1;
    s.helpersTotal = 4;
    return s;
}

} // namespace

class OmadamnTests : public QObject {
    Q_OBJECT

private slots:
    // --- the screen ---

    void screenDrawsBoxesTitlesAndDigits() {
        Screen screen(30, 8);
        screen.box(0, 0, 20, 6, {}, "PLUGINS", {}, "1 ■ = 1");
        const QStringList lines = screen.lines();
        QVERIFY(lines[0].startsWith("┌──"));
        QVERIFY(lines[0].mid(19, 1) == "┐");
        QVERIFY(lines[1].startsWith("│ :: PLUGINS"));
        QVERIFY(lines[5].startsWith("└─ 1 ■ = 1 ─"));
        // Clipped at the given width and at the screen's edge.
        QCOMPARE(screen.put(25, 7, "abcdefgh", {}), 33);
        QCOMPARE(screen.row(7).right(5), QString("abcde"));
        QCOMPARE(screen.put(0, 6, "abcdef", {}, 3), 3);
        QCOMPARE(screen.row(6).left(4), QString("abc "));
        // Three rows of block digits, a column apart.
        Screen digits(10, 3);
        QCOMPARE(digits.bigNumber(0, 0, "14", {}), Screen::bigNumberWidth("14"));
        QCOMPARE(digits.lines(), (QStringList{"▀█  █ █   ", " █  ▀▀█   ", "▄█▄   █   "}));
        QCOMPARE(Screen::superscript(15), QString("¹⁵"));
        QCOMPARE(Screen::elide("omacraft.agentdock", 8), QString("omacraf…"));
        QCOMPARE(Screen::elide("bar", 8), QString("bar"));
    }

    void screenRewritesOnlyRowsThatChanged() {
        Screen a(10, 3), b(10, 3);
        a.put(0, 1, "same", {});
        b.put(0, 1, "same", {});
        b.put(0, 2, "new", {0xff0000});
        const QString diff = b.toAnsi(&a, true);
        QVERIFY(diff.contains("\x1b[3;1H"));
        QVERIFY(!diff.contains("\x1b[2;1H"));
        QVERIFY(diff.contains("38;2;255;0;0"));
        // Without truecolour, the nearest of the 256.
        QVERIFY(b.toAnsi(&a, false).contains("38;5;196"));
        // Nothing earlier: everything, from a cleared screen.
        QVERIFY(b.toAnsi(nullptr, true).contains("\x1b[2J"));
    }

    // --- the parsers ---

    void readsTheDoctor() {
        const DoctorReport report = Scanner::parseDoctor(kDoctor);
        QCOMPARE(report.checks.size(), 7);
        QCOMPARE(report.checks[3].level, QString("warn"));
        QCOMPARE(report.checks[3].section, QString("Needed"));
        QCOMPARE(report.checks[4].level, QString("fail"));
        QCOMPARE(report.checks[6].section, QString("Optional"));
        QCOMPARE(report.machine.size(), 4);
        QCOMPARE(report.machine[1], (QPair<QString, QString>{"Kernel", "7.2.15-2-omarchy"}));
        QVERIFY(report.verdict.startsWith("Not ready"));
        // Its colours, when a terminal asked for them, don't get in the way.
        QCOMPARE(Scanner::parseDoctor("Needed\n\x1b[32m  ok\x1b[0m  Quickshell\n").checks.value(0).text, QString("Quickshell"));
    }

    void groupsTheShellsWarningsByPluginAndDay() {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        Snapshot s;
        PluginRow lock;
        lock.id = "omacraft.lock";
        s.plugins << lock;
        Scanner::parseShellJournal(journal(now), now, {"omacraft.lock"}, &s);
        // Two lock warnings that differ only in line numbers are one problem,
        // listed first because it's OmaCraft's.
        QCOMPARE(s.problems.size(), 3);
        QCOMPARE(s.problems[0].owner, QString("omacraft.lock"));
        QCOMPARE(s.problems[0].count, 2);
        QVERIFY(s.problems[0].ours);
        QVERIFY(s.problems[0].subject.startsWith("omacraft.lock/Service.qml"));
        QVERIFY(!s.problems[0].subject.contains("12"));
        QCOMPARE(s.problems[0].samples.size(), 2);
        // The rest by count; the drawer's is an error and nobody's here.
        QVERIFY(!s.problems[1].ours);
        QCOMPARE(s.plugins[0].warnings, 2);
        // Today has three, yesterday one; the pam chatter isn't counted.
        QCOMPARE(s.warningsPerDay.size(), Snapshot::kDays);
        QCOMPARE(s.warningsPerDay.last(), 3);
        QCOMPARE(s.warningsPerDay[Snapshot::kDays - 2], 1);
        // Events newest first: OmaCraft's own line is one, the chatter isn't.
        QCOMPARE(s.events.size(), 5);
        QCOMPARE(s.events.first().source, QString("omacraft"));
        QCOMPARE(s.events.first().level, QString("INFO"));
        QCOMPARE(s.events[1].level, QString("ERROR"));
        QCOMPARE(s.events[1].source, QString("nertwork.drawer"));
        // A plugin named at the end of a path is still its owner, and lines
        // that differ only in a memory address are one problem.
        QString owner;
        Scanner::subjectOf("WARN scene: Image at qs:///home/u/.config/omarchy/plugins/omacraft.lock\" cannot load", &owner);
        QCOMPARE(owner, QString("omacraft.lock"));
        const QString a = Scanner::subjectOf("WARN scene: qs:///p/plugins/omacraft.bar/Bar.qml:5: Slot_QML_135(0x7f9f4abe7300) is not", &owner);
        const QString b = Scanner::subjectOf("WARN scene: qs:///p/plugins/omacraft.bar/Bar.qml:5: Slot_QML_135(0x7f79e52b95c0) is not", &owner);
        QCOMPARE(a, b);
        // Quickshell's scanner remarks on every plugin's folder; that's the shell's.
        Scanner::subjectOf(R"(Module path "/home/u/.config/omarchy/plugins/omacraft.studio/bar" is outside of the config folder.)", &owner);
        QCOMPARE(owner, QString("shell"));
        // The level and the logging category are taken off the front.
        QVERIFY(s.events[1].message.startsWith("qs:///x/plugins/nertwork.drawer/Panel.qml"));
    }

    void keepsOnlyTheShellsAndOmacraftsCrashes() {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const QByteArray json = QString(R"([
            {"time": %1, "exe": "/usr/bin/quickshell", "sig": 11},
            {"time": %2, "exe": "/home/u/build/rektify", "sig": 11},
            {"time": %3, "exe": "/usr/bin/omacraft", "sig": 6}])")
                                    .arg((now - 100) * 1000000LL).arg((now - 50) * 1000000LL).arg((now - 86400) * 1000000LL)
                                    .toUtf8();
        Snapshot s;
        Scanner::parseCoredumps(json, now, &s);
        QCOMPARE(s.crashes.size(), 2);
        QCOMPARE(s.crashes[0].exe, QString("/usr/bin/quickshell"));
        QCOMPARE(s.crashes[1].signal, 6);
        QCOMPARE(s.crashesPerDay.last(), 1);
        // No dumps: empty, not broken.
        Scanner::parseCoredumps("", now, &s);
        QVERIFY(s.crashes.isEmpty());
    }

    void readsPacmansRecord() {
        Snapshot s;
        Scanner::parsePacmanDesc("%NAME%\nomacraft\n\n%VERSION%\n0.3.0-1\n\n%INSTALLDATE%\n1794762989\n", &s);
        QCOMPARE(s.packageVersion, QString("0.3.0-1"));
        QCOMPARE(s.installedAt.toSecsSinceEpoch(), 1794762989);
    }

    void readsTheThemesColours() {
        QTemporaryDir dir;
        put(dir.filePath("colors.toml"), "accent = \"#ef7e7c\"\nbackground = \"#0a0c0f\"\nforeground = \"#dfe1e4\"\n"
                                         "color1 = \"#fa776b\"\n");
        const Palette palette = Palette::read(dir.filePath("colors.toml"));
        QCOMPARE(palette.accent, 0xef7e7c);
        QCOMPARE(palette.red, 0xfa776b);
        QCOMPARE(palette.source, dir.filePath("colors.toml"));
        // Shades run from the background to the text.
        QCOMPARE(palette.shade(0), 0x0a0c0f);
        QCOMPARE(palette.shade(1), 0xdfe1e4);
        // No theme: defaults, not black on black.
        QVERIFY(Palette::read(dir.filePath("missing.toml")).source.isEmpty());
        QVERIFY(Palette::read({}).foreground != Palette::read({}).background);
    }

    // --- the dashboard ---

    void paintsEveryPartAtFullSize() {
        const Snapshot s = sample();
        ViewState state;
        Screen screen(150, 44);
        QVERIFY(View::paint(screen, s, state, Palette{}));
        const QString all = screen.lines().join('\n');
        for (const char *part : {"omadamn", "¹PLUGINS", "WARNINGS / DAY", "SINCE UPDATE", "CACHES", "MACHINE", "VERDICT",
                                 "FIX FIRST", "OmaCraft diagnostics", "³PLUGINS", "⁴PROBLEMS", "⁵LIVE EVENTS", "Enter open",
                                 "omacraft.lock", "launcher", "screens", "hyprskin", "1 of 4"})
            QVERIFY2(all.contains(QString::fromUtf8(part)), part);
        // The big digits for eleven days.
        QVERIFY(all.contains("▀█  ▀█"));
        for (const QString &line : screen.lines())
            QCOMPARE(line.toUcs4().size(), 150);
        // A list hidden with its key goes; the others widen.
        state.visible[3] = false;
        QVERIFY(View::paint(screen, s, state, Palette{}));
        QVERIFY(!screen.lines().join('\n').contains("⁴PROBLEMS"));
        // The detail window over it all.
        const auto details = View::details(s, Pane::Problems, 0);
        state.detailOpen = true;
        state.detailTitle = details.first;
        state.detailLines = details.second;
        QVERIFY(View::paint(screen, s, state, Palette{}));
        QVERIFY(screen.lines().join('\n').contains("Problem · omacraft.lock"));
        QVERIFY(screen.lines().join('\n').contains("esc close"));
    }

    void saysWhatSizeItNeeds() {
        Screen screen(100, 30);
        QVERIFY(!View::paint(screen, sample(), ViewState{}, Palette{}));
        const QString all = screen.lines().join('\n');
        QVERIFY(all.contains(QString("at least %1×%2").arg(View::kMinWidth).arg(View::kMinHeight)));
        QVERIFY(all.contains("this one is 100×30"));
        // The smallest it takes draws whole.
        Screen smallest(View::kMinWidth, View::kMinHeight);
        QVERIFY(View::paint(smallest, sample(), ViewState{}, Palette{}));
    }

    void paintsWhileStillReading() {
        Snapshot s;
        s.pending = {"plugins", "doctor", "journal", "crashes"};
        Screen screen(150, 44);
        QVERIFY(View::paint(screen, s, ViewState{}, Palette{}));
        const QString all = screen.lines().join('\n');
        QVERIFY(all.contains("asking the shell…"));
        QVERIFY(all.contains("reading the journal…"));
        QVERIFY(all.contains("running the doctor…"));
        QVERIFY(!all.contains("FIX FIRST") && !all.contains("ALL CLEAR"));
    }

    void opensTheSelectedRow() {
        const Snapshot s = sample();
        auto plugin = View::details(s, Pane::Plugins, 2);
        QCOMPARE(plugin.first, QString("omacraft.lock"));
        QVERIFY(plugin.second.join('\n').contains("warnings: 2"));
        QVERIFY(plugin.second.join('\n').contains("Service.qml"));
        auto event = View::details(s, Pane::Events, 0);
        QVERIFY(event.first.startsWith("Event · "));
        // Past the end: nothing to open.
        QVERIFY(View::details(s, Pane::Plugins, 99).first.isEmpty());
    }

    void reportsAsMarkdown() {
        const QString report = View::report(sample());
        for (const char *part : {"# OmaDamn report", "Health: **fail**", "## Checks", "- fail Quickshell is not installed",
                                 "| omacraft.burn | Broken link | package | 0 |", "## Problems", "## Caches", "Kernel: 7.2.15"})
            QVERIFY2(report.contains(QString::fromUtf8(part)), part);
        QCOMPARE(View::bytes(150 << 20), QString("150 MiB"));
        QCOMPARE(View::bytes(1536), QString("1.5 KiB"));
        QCOMPARE(View::ago(1000, 1000 + 7200), QString("2 h"));
    }

    void decodesTheKeys() {
        QCOMPARE(Dashboard::decodeKeys("\x1b[A\x1b[B\x1b[5~\x1b[Z\tq\r"),
                 (QStringList{"up", "down", "pgup", "backtab", "tab", "q", "enter"}));
        // A lone escape is Esc; Ctrl+C quits; sequences it doesn't use are skipped.
        QCOMPARE(Dashboard::decodeKeys("\x1b"), QStringList{"esc"});
        QCOMPARE(Dashboard::decodeKeys("\x03"), QStringList{"q"});
        QCOMPARE(Dashboard::decodeKeys("\x1b[200~x"), QStringList{"x"});
        QCOMPARE(Dashboard::decodeKeys("\x1bOH\x1b[4~"), (QStringList{"home", "end"}));
    }

    void opensInTheUsersTerminal() {
        QCOMPARE(Launcher::command("/usr/bin/omacraft", true, true),
                 (QStringList{"omarchy-launch-or-focus-tui", "--app-id=org.omarchy.omadamn", "/usr/bin/omacraft", "omadamn"}));
        QCOMPARE(Launcher::command("/b/omacraft", false, true),
                 (QStringList{"xdg-terminal-exec", "--app-id=org.omarchy.omadamn", "-e", "/b/omacraft", "omadamn"}));
        QVERIFY(Launcher::command("/b/omacraft", false, false).isEmpty());
    }

    void scansFilesWithoutAskingTheSystem() {
        QTemporaryDir home;
        put(home.filePath(".cache/omacraft/intro/a.json"), QByteArray(4096, 'x'));
        put(home.filePath(".local/state/omarchy/current/theme.name"), "hyprskin\n");
        qputenv("XDG_CACHE_HOME", home.filePath(".cache").toUtf8());
        qputenv("XDG_STATE_HOME", home.filePath(".local/state").toUtf8());
        qputenv("XDG_DATA_HOME", home.filePath(".local/share").toUtf8());
        const auto restore = qScopeGuard([] {
            qunsetenv("XDG_CACHE_HOME");
            qunsetenv("XDG_STATE_HOME");
            qunsetenv("XDG_DATA_HOME");
        });
        Scanner scanner(home.path(), false);
        scanner.scan();
        QTRY_VERIFY(!scanner.scanning());
        const Snapshot &s = scanner.snapshot();
        QCOMPARE(s.themeName, QString("hyprskin"));
        QCOMPARE(s.caches.size(), 1);
        QCOMPARE(s.caches.first().name, QString("intro reels"));
        QCOMPARE(s.caches.first().bytes, 4096);
        QVERIFY(!s.plugins.isEmpty());
    }
};

int runOmadamnTests(int argc, char **argv)
{
    OmadamnTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "omadamn_tests.moc"
