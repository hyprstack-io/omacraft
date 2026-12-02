#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// OmaDamn's drawing surface: a grid of terminal cells, each one character
// with a colour, drawn into by the dashboard and written to the terminal as
// ANSI escapes. Only rows that changed since the last frame are written, so a
// redraw doesn't flicker. Every glyph used is one column wide (box drawing,
// block elements, ■, superscripts).
namespace Omadamn {

struct Style {
    int fg = -1;   // 0xRRGGBB, or -1 for the terminal's own
    int bg = -1;
    bool bold = false;
    bool underline = false;

    bool operator==(const Style &other) const = default;
};

struct Cell {
    char32_t ch = U' ';
    Style style;

    bool operator==(const Cell &other) const = default;
};

class Screen {
public:
    Screen(int width = 0, int height = 0);

    int width() const { return m_width; }
    int height() const { return m_height; }
    void clear();

    // Draws text from (x, y), clipped to maxWidth columns (and the screen).
    // Returns the column after the last one drawn.
    int put(int x, int y, const QString &text, const Style &style, int maxWidth = -1);
    // Text right-aligned so its last character sits at column right.
    void putRight(int right, int y, const QString &text, const Style &style);
    void set(int x, int y, char32_t ch, const Style &style);
    void fill(int x, int y, int width, int height, char32_t ch, const Style &style);
    // A thin box, its inside cleared, with its title on the first row inside
    // after "::" and an optional legend set into the bottom edge.
    void box(int x, int y, int width, int height, const Style &border, const QString &title = {},
             const Style &titleStyle = {}, const QString &legend = {}, const Style &legendStyle = {});
    void hline(int x, int y, int length, const Style &style, char32_t ch = U'─');
    void vline(int x, int y, int length, const Style &style, char32_t ch = U'│');
    // A number in three-row block digits; returns its width in columns.
    int bigNumber(int x, int y, const QString &digits, const Style &style);
    static int bigNumberWidth(const QString &digits);

    const Cell &at(int x, int y) const { return m_cells[y * m_width + x]; }
    QString row(int y) const;
    // Every row as plain text, for tests and the plain report.
    QStringList lines() const;

    // What to write to turn previous (same size) into this; a full redraw
    // when previous is null or another size. truecolor false maps colours to
    // the 256-colour palette.
    QString toAnsi(const Screen *previous, bool truecolor) const;

    static QString superscript(int n);
    // Text cut to width, ending in an ellipsis when it was longer.
    static QString elide(const QString &text, int width);

private:
    int m_width;
    int m_height;
    QList<Cell> m_cells;
};

} // namespace Omadamn
