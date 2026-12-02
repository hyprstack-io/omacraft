#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "scan.h"
#include "screen.h"

// How OmaDamn lays out and paints a Snapshot. Pure: the same snapshot, state
// and time always paint the same screen, so the tests can look at any frame.
namespace Omadamn {

// The Omarchy theme's colours, read from its colors.toml.
struct Palette {
    int foreground = 0xd8dee9;
    int background = 0x0b0e14;
    int accent = 0x7aa2f7;
    int red = 0xf7768e;
    int yellow = 0xe0af68;
    int green = 0x9ece6a;
    int blue = 0x7aa2f7;
    int magenta = 0xbb9af7;
    int cyan = 0x7dcfff;
    int selection = 0x283457;
    QString source; // the file it came from, empty for these defaults

    // Shades between the background and the text, 0 to 1.
    int shade(double amount) const;
    int soft() const { return shade(0.78); }
    int muted() const { return shade(0.52); }
    int faint() const { return shade(0.30); }
    int border() const { return shade(0.22); }

    static Palette read(const QString &colorsToml);
    // The current theme's colors.toml under home, or empty.
    static QString currentPath(const QString &home);
};

enum class Pane { Plugins = 0, Problems = 1, Events = 2 };

struct ViewState {
    // 1-5: the instruments, the subsystems, plugins, problems, live events.
    bool visible[5] = {true, true, true, true, true};
    Pane focus = Pane::Plugins;
    int selected[3] = {0, 0, 0};
    int top[3] = {0, 0, 0}; // first row shown, per list

    bool detailOpen = false;
    QString detailTitle;
    QStringList detailLines;
    int detailTop = 0;

    QString toast;      // a short note in the header, e.g. where a report went
    bool following = false;
    bool truecolor = true;
    double intro = 1.0; // 0..1 through the opening animation; 1 when done
    double clock = 0;   // seconds, for the logo's shimmer
};

class View {
public:
    static constexpr int kMinWidth = 140;
    static constexpr int kMinHeight = 40;

    // Paints everything; returns false when the terminal is too small (and
    // paints a note saying what's needed instead).
    static bool paint(Screen &screen, const Snapshot &snapshot, const ViewState &state, const Palette &palette);

    // How many rows a list shows at this height, for paging.
    static int listRows(int height, const ViewState &state);
    // The rows a list has, for selection.
    static int rowCount(const Snapshot &snapshot, Pane pane);
    // The detail window's title and text for the selected row.
    static QPair<QString, QStringList> details(const Snapshot &snapshot, Pane pane, int row);
    // The whole snapshot as Markdown: the export, and the report printed
    // when there's no terminal to draw in.
    static QString report(const Snapshot &snapshot);

    static QString bytes(qint64 bytes);
    // "today", "3 d", "2 h": how long ago, short.
    static QString ago(qint64 when, qint64 now);
};

} // namespace Omadamn
