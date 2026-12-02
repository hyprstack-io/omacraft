#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include "scan.h"
#include "screen.h"
#include "view.h"

class QSocketNotifier;

// OmaDamn: `omacraft omadamn`, a full-screen terminal dashboard of how
// OmaCraft and its plugins are doing on this machine. It reads everything
// and changes nothing. In a terminal it draws the dashboard and follows the
// shell's journal live; anywhere else (piped, NO_COLOR, --plain) it prints
// the same findings as a Markdown report and exits.
namespace Omadamn {

class Dashboard : public QObject {
    Q_OBJECT

public:
    struct Options {
        bool animate = true;
        bool plain = false;
    };

    explicit Dashboard(const Options &options, QObject *parent = nullptr);
    ~Dashboard() override;

    // Starts; the event loop then runs until q. Returns false when there's
    // no terminal to draw in (the plain report runs instead).
    int run();

    // One key, as the input decoder names it: "up", "down", "pgup", "pgdn",
    // "home", "end", "tab", "backtab", "enter", "esc", or the character.
    void key(const QString &name);
    // Bytes from the terminal to key names.
    static QStringList decodeKeys(const QByteArray &bytes);

    const ViewState &state() const { return m_state; }

private:
    void enterTerminal();
    void leaveTerminal();
    void readInput();
    void resize();
    void draw();
    void tick();
    void openDetail();
    void exportReport();
    void copyDetail();
    void setToast(const QString &text);
    void followJournal();
    void move(int by);
    void reloadPalette();

    Options m_options;
    Scanner m_scanner;
    Snapshot m_live; // the scan, with live events added on top
    ViewState m_state;
    Palette m_palette;
    QString m_palettePath;
    qint64 m_paletteStamp = 0;
    Screen m_screen;
    Screen m_previous;
    bool m_drawn = false;
    QSocketNotifier *m_input = nullptr;
    QSocketNotifier *m_signals = nullptr;
    QTimer m_frame;
    QTimer m_toastTimer;
    QTimer m_themeTimer;
    QElapsedTimer m_clock;
    qint64 m_introStart = -1;
    QProcess m_follow;
    QByteArray m_followBuffer;
    bool m_terminal = false;
};

} // namespace Omadamn
