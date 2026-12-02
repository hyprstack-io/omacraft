#include "screen.h"

#include <QHash>

#include <cstdlib>

namespace Omadamn {

namespace {

// Three rows of half blocks per digit, three columns wide.
const QHash<QChar, QStringList> &digitFont() {
    static const QHash<QChar, QStringList> font{
        {'0', {"█▀█", "█ █", "█▄█"}}, {'1', {"▀█ ", " █ ", "▄█▄"}}, {'2', {"▀▀█", "█▀▀", "█▄▄"}},
        {'3', {"▀▀█", " ▀█", "▄▄█"}}, {'4', {"█ █", "▀▀█", "  █"}}, {'5', {"█▀▀", "▀▀█", "▄▄█"}},
        {'6', {"█▀▀", "█▀█", "█▄█"}}, {'7', {"▀▀█", "  █", "  █"}}, {'8', {"█▀█", "█▀█", "█▄█"}},
        {'9', {"█▀█", "▀▀█", "▄▄█"}}, {'.', {" ", " ", "▄"}},         {'-', {"  ", "▀▀", "  "}},
    };
    return font;
}

int to256(int rgb) {
    const int r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
    // Greys go to the 24-step ramp, colours to the 6x6x6 cube.
    if (std::abs(r - g) < 10 && std::abs(g - b) < 10) {
        const int grey = (r + g + b) / 3;
        if (grey < 8)
            return 16;
        if (grey > 238)
            return 231;
        return 232 + (grey - 8) / 10;
    }
    auto level = [](int v) { return v < 48 ? 0 : v < 115 ? 1 : (v - 35) / 40; };
    return 16 + 36 * level(r) + 6 * level(g) + level(b);
}

QString sgr(const Style &style, bool truecolor) {
    QString out = "\x1b[0";
    if (style.bold)
        out += ";1";
    if (style.underline)
        out += ";4";
    auto colour = [&](int base, int rgb) {
        if (rgb < 0)
            return;
        if (truecolor)
            out += QString(";%1;2;%2;%3;%4").arg(base).arg((rgb >> 16) & 0xff).arg((rgb >> 8) & 0xff).arg(rgb & 0xff);
        else
            out += QString(";%1;5;%2").arg(base).arg(to256(rgb));
    };
    colour(38, style.fg);
    colour(48, style.bg);
    return out + "m";
}

} // namespace

Screen::Screen(int width, int height)
    : m_width(qMax(0, width)), m_height(qMax(0, height)), m_cells(m_width * m_height) {}

void Screen::clear() { m_cells.fill(Cell{}); }

void Screen::set(int x, int y, char32_t ch, const Style &style) {
    if (x < 0 || y < 0 || x >= m_width || y >= m_height)
        return;
    m_cells[y * m_width + x] = Cell{ch, style};
}

int Screen::put(int x, int y, const QString &text, const Style &style, int maxWidth) {
    const QList<uint> codes = text.toUcs4();
    int column = x;
    for (const uint code : codes) {
        if (maxWidth >= 0 && column - x >= maxWidth)
            break;
        if (code == '\n' || code == '\r' || code == '\t')
            set(column, y, U' ', style);
        else
            set(column, y, char32_t(code), style);
        ++column;
    }
    return column;
}

void Screen::putRight(int right, int y, const QString &text, const Style &style) {
    put(right - int(text.toUcs4().size()) + 1, y, text, style);
}

void Screen::fill(int x, int y, int width, int height, char32_t ch, const Style &style) {
    for (int row = y; row < y + height; ++row)
        for (int column = x; column < x + width; ++column)
            set(column, row, ch, style);
}

void Screen::hline(int x, int y, int length, const Style &style, char32_t ch) {
    for (int i = 0; i < length; ++i)
        set(x + i, y, ch, style);
}

void Screen::vline(int x, int y, int length, const Style &style, char32_t ch) {
    for (int i = 0; i < length; ++i)
        set(x, y + i, ch, style);
}

void Screen::box(int x, int y, int width, int height, const Style &border, const QString &title,
                 const Style &titleStyle, const QString &legend, const Style &legendStyle) {
    if (width < 2 || height < 2)
        return;
    hline(x + 1, y, width - 2, border);
    hline(x + 1, y + height - 1, width - 2, border);
    vline(x, y + 1, height - 2, border);
    vline(x + width - 1, y + 1, height - 2, border);
    set(x, y, U'┌', border);
    set(x + width - 1, y, U'┐', border);
    set(x, y + height - 1, U'└', border);
    set(x + width - 1, y + height - 1, U'┘', border);
    // The inside is cleared, so a box drawn over something stands alone.
    fill(x + 1, y + 1, width - 2, height - 2, U' ', Style{});
    // The title sits on the first row inside, after "::".
    if (!title.isEmpty() && height > 2) {
        const int end = put(x + 2, y + 1, ":: ", border, width - 4);
        put(end, y + 1, title, titleStyle, width - 2 - (end - x));
    }
    if (!legend.isEmpty())
        put(x + 2, y + height - 1, " " + elide(legend, width - 6) + " ", legendStyle, width - 4);
}

int Screen::bigNumberWidth(const QString &digits) {
    int width = 0;
    for (const QChar c : digits)
        width += digitFont().value(c, {" "}).first().size() + 1;
    return qMax(0, width - 1);
}

int Screen::bigNumber(int x, int y, const QString &digits, const Style &style) {
    int column = x;
    for (const QChar c : digits) {
        const QStringList glyph = digitFont().value(c, {" ", " ", " "});
        for (int row = 0; row < 3; ++row)
            put(column, y + row, glyph.value(row), style);
        column += glyph.first().size() + 1;
    }
    return column - x - 1;
}

QString Screen::row(int y) const {
    QString out;
    for (int x = 0; x < m_width; ++x)
        out += QString::fromUcs4(&at(x, y).ch, 1);
    return out;
}

QStringList Screen::lines() const {
    QStringList out;
    for (int y = 0; y < m_height; ++y)
        out << row(y);
    return out;
}

QString Screen::toAnsi(const Screen *previous, bool truecolor) const {
    const bool full = !previous || previous->m_width != m_width || previous->m_height != m_height;
    QString out;
    if (full)
        out += "\x1b[0m\x1b[2J";
    for (int y = 0; y < m_height; ++y) {
        if (!full) {
            bool same = true;
            for (int x = 0; x < m_width && same; ++x)
                same = at(x, y) == previous->at(x, y);
            if (same)
                continue;
        }
        out += QString("\x1b[%1;1H").arg(y + 1);
        Style current;
        bool first = true;
        for (int x = 0; x < m_width; ++x) {
            const Cell &cell = at(x, y);
            if (first || !(cell.style == current)) {
                out += sgr(cell.style, truecolor);
                current = cell.style;
                first = false;
            }
            out += QString::fromUcs4(&cell.ch, 1);
        }
    }
    return out + "\x1b[0m";
}

QString Screen::superscript(int n) {
    static const QString digits = QString::fromUtf8("⁰¹²³⁴⁵⁶⁷⁸⁹");
    QString out;
    for (const QChar c : QString::number(n))
        out += digits.at(c.digitValue());
    return out;
}

QString Screen::elide(const QString &text, int width) {
    if (width <= 0)
        return {};
    const QList<uint> codes = text.toUcs4();
    if (codes.size() <= width)
        return text;
    return QString::fromUcs4(reinterpret_cast<const char32_t *>(codes.constData()), width - 1) + QString::fromUtf8("…");
}

} // namespace Omadamn
