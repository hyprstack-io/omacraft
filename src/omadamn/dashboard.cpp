#include "dashboard.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QTextStream>

#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include "../proc.h"

namespace Omadamn {

namespace {

// The terminal as it was, put back on the way out however that happens.
struct termios g_saved;
bool g_raw = false;
int g_signalPipe[2] = {-1, -1};

void restoreTerminal() {
    if (!g_raw)
        return;
    // Leave the alternate screen, show the cursor, reset colours.
    const char out[] = "\x1b[0m\x1b[?25h\x1b[?1049l";
    (void)!::write(STDOUT_FILENO, out, sizeof(out) - 1);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_saved);
    g_raw = false;
}

void onSignal(int number) {
    const char byte = char(number);
    (void)!::write(g_signalPipe[1], &byte, 1);
}

void writeOut(const QString &text) {
    const QByteArray bytes = text.toUtf8();
    qsizetype done = 0;
    while (done < bytes.size()) {
        const ssize_t n = ::write(STDOUT_FILENO, bytes.constData() + done, size_t(bytes.size() - done));
        if (n <= 0)
            break;
        done += n;
    }
}

constexpr double kIntroSeconds = 1.1;

} // namespace

Dashboard::Dashboard(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_scanner(QString(), true, this) {
    connect(&m_scanner, &Scanner::changed, this, [this] {
        // Live events that came in since the scan stay on top of it.
        const QList<Event> live = m_live.events;
        const qint64 newest = m_scanner.snapshot().events.isEmpty() ? 0 : m_scanner.snapshot().events.first().time;
        m_live = m_scanner.snapshot();
        QList<Event> extra;
        for (const Event &event : live)
            if (event.time > newest)
                extra << event;
        m_live.events = extra + m_live.events;
        if (m_terminal)
            draw();
    });
    m_frame.setInterval(1000 / 30);
    connect(&m_frame, &QTimer::timeout, this, &Dashboard::tick);
    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, this, [this] {
        m_state.toast.clear();
        draw();
    });
    // A theme switch repaints in the new colours.
    m_themeTimer.setInterval(2000);
    connect(&m_themeTimer, &QTimer::timeout, this, &Dashboard::reloadPalette);
    m_clock.start();
}

Dashboard::~Dashboard() {
    if (m_follow.state() != QProcess::NotRunning) {
        m_follow.kill();
        m_follow.waitForFinished(1000);
    }
    leaveTerminal();
}

void Dashboard::reloadPalette() {
    const QString path = Palette::currentPath(QDir::homePath());
    const qint64 stamp = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    if (path == m_palettePath && stamp == m_paletteStamp)
        return;
    m_palettePath = path;
    m_paletteStamp = stamp;
    m_palette = Palette::read(path);
    if (m_terminal) {
        m_drawn = false; // every cell's colour changed
        draw();
    }
}

int Dashboard::run() {
    reloadPalette();
    const bool tty = isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
    const QString term = qEnvironmentVariable("TERM");
    if (m_options.plain || !tty || qEnvironmentVariableIsSet("NO_COLOR") || term.isEmpty() || term == "dumb") {
        // Print the findings once the scan is done.
        connect(&m_scanner, &Scanner::changed, this, [this] {
            if (m_scanner.scanning())
                return;
            QTextStream(stdout) << View::report(m_scanner.snapshot());
            QCoreApplication::exit(0);
        });
        m_scanner.scan();
        return 0;
    }
    const QString colorterm = qEnvironmentVariable("COLORTERM");
    m_state.truecolor = colorterm == "truecolor" || colorterm == "24bit";
    m_state.intro = m_options.animate ? 0.0 : 1.0;
    enterTerminal();
    m_scanner.scan();
    followJournal();
    m_themeTimer.start();
    m_frame.start();
    draw();
    return 0;
}

void Dashboard::enterTerminal() {
    tcgetattr(STDIN_FILENO, &g_saved);
    struct termios raw = g_saved;
    // No line editing or echo; signals stay, so Ctrl+C still quits.
    raw.c_lflag &= ~tcflag_t(ICANON | ECHO | IEXTEN);
    raw.c_iflag &= ~tcflag_t(IXON | ICRNL);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    g_raw = true;
    std::atexit(restoreTerminal);
    writeOut("\x1b[?1049h\x1b[?25l\x1b[2J");
    m_terminal = true;

    // Signals come through a pipe, so they're handled on the event loop.
    if (::pipe(g_signalPipe) == 0) {
        fcntl(g_signalPipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_signalPipe[1], F_SETFL, O_NONBLOCK);
        struct sigaction action {};
        action.sa_handler = onSignal;
        sigemptyset(&action.sa_mask);
        for (int number : {SIGWINCH, SIGINT, SIGTERM, SIGHUP})
            sigaction(number, &action, nullptr);
        m_signals = new QSocketNotifier(g_signalPipe[0], QSocketNotifier::Read, this);
        connect(m_signals, &QSocketNotifier::activated, this, [this] {
            char bytes[16];
            const ssize_t n = ::read(g_signalPipe[0], bytes, sizeof bytes);
            for (ssize_t i = 0; i < n; ++i) {
                if (bytes[i] == SIGWINCH)
                    resize();
                else
                    QCoreApplication::exit(bytes[i] == SIGINT ? 130 : 0);
            }
        });
    }
    m_input = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_input, &QSocketNotifier::activated, this, &Dashboard::readInput);
    resize();
}

void Dashboard::leaveTerminal() {
    if (!m_terminal)
        return;
    m_terminal = false;
    restoreTerminal();
}

void Dashboard::resize() {
    struct winsize size {};
    int width = 150, height = 44;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) {
        width = size.ws_col;
        height = size.ws_row;
    }
    m_screen = Screen(width, height);
    m_drawn = false;
    draw();
}

void Dashboard::draw() {
    if (!m_terminal)
        return;
    View::paint(m_screen, m_live, m_state, m_palette);
    writeOut(m_screen.toAnsi(m_drawn ? &m_previous : nullptr, m_state.truecolor));
    m_previous = m_screen;
    m_drawn = true;
}

void Dashboard::tick() {
    const double seconds = m_clock.elapsed() / 1000.0;
    m_state.clock = seconds;
    if (m_state.intro < 1.0) {
        // The opening starts once there's something to open onto.
        if (m_introStart < 0 && !m_live.plugins.isEmpty())
            m_introStart = m_clock.elapsed();
        if (m_introStart >= 0)
            m_state.intro = qMin(1.0, (m_clock.elapsed() - m_introStart) / 1000.0 / kIntroSeconds);
    }
    draw();
    // Settled: a slower beat is enough for the logo's shimmer.
    m_frame.setInterval(m_state.intro < 1.0 ? 1000 / 30 : 1000 / 12);
}

QStringList Dashboard::decodeKeys(const QByteArray &bytes) {
    static const QList<QPair<QByteArray, QString>> sequences{
        {"\x1b[A", "up"},     {"\x1b[B", "down"},  {"\x1b[C", "right"}, {"\x1b[D", "left"},
        {"\x1bOA", "up"},     {"\x1bOB", "down"},  {"\x1bOC", "right"}, {"\x1bOD", "left"},
        {"\x1b[5~", "pgup"},  {"\x1b[6~", "pgdn"}, {"\x1b[H", "home"},  {"\x1b[F", "end"},
        {"\x1b[1~", "home"},  {"\x1b[4~", "end"},  {"\x1bOH", "home"},  {"\x1bOF", "end"},
        {"\x1b[Z", "backtab"},
    };
    QStringList keys;
    int i = 0;
    while (i < bytes.size()) {
        const char c = bytes[i];
        if (c == '\x1b') {
            bool matched = false;
            for (const auto &sequence : sequences) {
                if (bytes.mid(i, sequence.first.size()) == sequence.first) {
                    keys << sequence.second;
                    i += int(sequence.first.size());
                    matched = true;
                    break;
                }
            }
            if (matched)
                continue;
            if (i + 1 < bytes.size() && (bytes[i + 1] == '[' || bytes[i + 1] == 'O')) {
                // A sequence this doesn't use: skip to its final byte.
                int j = i + 2;
                while (j < bytes.size() && !(bytes[j] >= '@' && bytes[j] <= '~'))
                    ++j;
                i = j + 1;
                continue;
            }
            keys << "esc";
            ++i;
            continue;
        }
        if (c == '\t')
            keys << "tab";
        else if (c == '\r' || c == '\n')
            keys << "enter";
        else if (c == 3)
            keys << "q";
        else if (uchar(c) >= 0x20 && uchar(c) < 0x7f)
            keys << QString(QChar(c));
        ++i;
    }
    return keys;
}

void Dashboard::readInput() {
    char buffer[256];
    const ssize_t n = ::read(STDIN_FILENO, buffer, sizeof buffer);
    if (n <= 0)
        return;
    for (const QString &name : decodeKeys(QByteArray(buffer, int(n))))
        key(name);
}

void Dashboard::move(int by) {
    const int pane = int(m_state.focus);
    const int rows = View::rowCount(m_live, m_state.focus);
    if (rows == 0)
        return;
    int &selected = m_state.selected[pane];
    int &top = m_state.top[pane];
    selected = std::clamp(selected + by, 0, rows - 1);
    const int visible = View::listRows(m_screen.height(), m_state);
    if (selected < top)
        top = selected;
    if (selected >= top + visible)
        top = selected - visible + 1;
}

void Dashboard::key(const QString &name) {
    if (m_state.detailOpen) {
        if (name == "esc" || name == "q" || name == "enter")
            m_state.detailOpen = false;
        else if (name == "up")
            m_state.detailTop = qMax(0, m_state.detailTop - 1);
        else if (name == "down")
            m_state.detailTop = qMin(qMax(0, int(m_state.detailLines.size()) - 3), m_state.detailTop + 1);
        else if (name == "c")
            copyDetail();
        draw();
        return;
    }
    const int page = View::listRows(m_screen.height(), m_state);
    if (name == "q" || name == "esc") {
        QCoreApplication::exit(0);
        return;
    }
    if (name.size() == 1 && name[0] >= '1' && name[0] <= '5') {
        const int i = name[0].digitValue() - 1;
        m_state.visible[i] = !m_state.visible[i];
        // Focus moves off a list that went away.
        if (!m_state.visible[int(m_state.focus) + 2])
            key("tab");
    } else if (name == "tab" || name == "backtab") {
        const int step = name == "tab" ? 1 : 2;
        for (int tries = 0; tries < 3; ++tries) {
            m_state.focus = Pane((int(m_state.focus) + step) % 3);
            if (m_state.visible[int(m_state.focus) + 2])
                break;
        }
    } else if (name == "up" || name == "k") {
        move(-1);
    } else if (name == "down" || name == "j") {
        move(1);
    } else if (name == "pgup") {
        move(-page);
    } else if (name == "pgdn") {
        move(page);
    } else if (name == "home") {
        move(-1000000);
    } else if (name == "end") {
        move(1000000);
    } else if (name == "enter") {
        openDetail();
    } else if (name == "e") {
        exportReport();
    } else if (name == "r") {
        if (!m_scanner.scanning()) {
            m_scanner.scan();
            setToast("rescanning…");
        }
    }
    draw();
}

void Dashboard::openDetail() {
    const auto details = View::details(m_live, m_state.focus, m_state.selected[int(m_state.focus)]);
    if (details.first.isEmpty())
        return;
    m_state.detailTitle = details.first;
    m_state.detailLines = details.second;
    m_state.detailTop = 0;
    m_state.detailOpen = true;
}

void Dashboard::copyDetail() {
    const QString text = m_state.detailTitle + "\n\n" + m_state.detailLines.join('\n') + "\n";
    QProcess copy;
    copy.start("wl-copy", {});
    if (!copy.waitForStarted(2000)) {
        setToast("wl-copy isn't installed, so nothing was copied");
        return;
    }
    copy.write(text.toUtf8());
    copy.closeWriteChannel();
    copy.waitForFinished(2000);
    setToast(copy.exitCode() == 0 ? "copied" : "couldn't copy");
}

void Dashboard::exportReport() {
    const QString dir = QDir::homePath() + "/omacraft-reports";
    const QString path = dir + "/omadamn-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".md";
    QString error;
    if (Proc::writeAtomically(path, View::report(m_live).toUtf8(), &error))
        setToast("report saved to ~/omacraft-reports/" + QFileInfo(path).fileName());
    else
        setToast(error);
}

void Dashboard::setToast(const QString &text) {
    m_state.toast = text;
    m_toastTimer.start(5000);
}

void Dashboard::followJournal() {
    connect(&m_follow, &QProcess::readyReadStandardOutput, this, [this] {
        m_followBuffer += m_follow.readAllStandardOutput();
        int cut;
        bool added = false;
        while ((cut = int(m_followBuffer.indexOf('\n'))) >= 0) {
            const QByteArray line = m_followBuffer.left(cut);
            m_followBuffer.remove(0, cut + 1);
            Event event;
            if (Scanner::parseEvent(QString::fromUtf8(line), &event)) {
                m_live.events.prepend(event);
                added = true;
            }
        }
        while (m_live.events.size() > 500)
            m_live.events.removeLast();
        if (added) {
            // The selection stays on the row it was on.
            if (m_state.focus == Pane::Events && m_state.selected[2] > 0)
                ++m_state.selected[2];
            draw();
        }
    });
    connect(&m_follow, &QProcess::stateChanged, this, [this](QProcess::ProcessState s) {
        m_state.following = s == QProcess::Running;
    });
    m_follow.start("journalctl", {"--user", "-t", "omarchy-shell", "-t", "omacraft", "-f", "-n", "0", "-o",
                                  "short-unix", "--no-pager", "-q"});
}

} // namespace Omadamn
