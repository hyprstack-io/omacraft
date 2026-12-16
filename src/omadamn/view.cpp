#include "view.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace Omadamn {

namespace {

const QStringList kLogoBig{
    " ██████╗ ███╗   ███╗ █████╗ ██████╗  █████╗ ███╗   ███╗███╗   ██╗",
    "██╔═══██╗████╗ ████║██╔══██╗██╔══██╗██╔══██╗████╗ ████║████╗  ██║",
    "██║   ██║██╔████╔██║███████║██║  ██║███████║██╔████╔██║██╔██╗ ██║",
    "██║   ██║██║╚██╔╝██║██╔══██║██║  ██║██╔══██║██║╚██╔╝██║██║╚██╗██║",
    "╚██████╔╝██║ ╚═╝ ██║██║  ██║██████╔╝██║  ██║██║ ╚═╝ ██║██║ ╚████║",
    " ╚═════╝ ╚═╝     ╚═╝╚═╝  ╚═╝╚═════╝ ╚═╝  ╚═╝╚═╝     ╚═╝╚═╝  ╚═══╝",
};
const QStringList kLogoSmall{
    "╔═╗╔╦╗╔═╗╔╦╗╔═╗╔╦╗╔╗╔",
    "║ ║║║║╠═╣ ║║╠═╣║║║║║║",
    "╚═╝╩ ╩╩ ╩═╩╝╩ ╩╩ ╩╝╚╝",
};

// The lists take what the instruments and the middle (17 rows, or 3 when
// the subsystems are hidden) leave.
int listHeightFor(int height, const ViewState &state) {
    const int instHeight = state.visible[0] ? (height >= 44 ? 14 : 12) : 0;
    const int middle = state.visible[1] ? 17 : 9;
    return qMax(8, height - 2 - instHeight - middle);
}

// Which side of the board each plugin's subsystem sits on.
struct Group {
    QString name;
    QStringList ids;
};
const QList<Group> kLeftGroups{
    {"bar", {"omacraft.bar", "skll.bar"}},
    {"launcher", {"omacraft.studio", "omacraft.rofioma", "omacraft.hyprcraft"}},
    {"windows", {"omacraft.burn", "omacraft.animations"}},
};
const QList<Group> kRightGroups{
    {"desktop", {"omacraft.agentdock", "omacraft.folders", "omacraft.wallpicker", "omacraft.hyprvyzr"}},
    {"screens", {"omacraft.lock", "omacraft.omascii"}},
};

int mix(int a, int b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto channel = [&](int shift) {
        const int x = (a >> shift) & 0xff, y = (b >> shift) & 0xff;
        return int(std::lround(x + (y - x) * t)) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}

int luminance(int rgb) {
    return (((rgb >> 16) & 0xff) * 299 + ((rgb >> 8) & 0xff) * 587 + (rgb & 0xff) * 114) / 1000;
}

double ease(double t) { return 1 - std::pow(1 - std::clamp(t, 0.0, 1.0), 3); }

QString levelOf(const PluginRow &p) {
    if (p.broken)
        return "fail";
    if (p.installed && p.enabled)
        return "ok";
    if (p.installed)
        return "off";
    return "none";
}

// Everything paint needs about one frame.
struct Painter {
    Screen &s;
    const Snapshot &snap;
    const ViewState &state;
    const Palette &pal;
    qint64 now = QDateTime::currentSecsSinceEpoch();

    Style text() const { return {pal.foreground}; }
    Style soft() const { return {pal.soft()}; }
    Style muted() const { return {pal.muted()}; }
    Style faint() const { return {pal.faint()}; }
    Style border() const { return {pal.border()}; }
    Style bold(int colour) const { return {colour, -1, true}; }
    Style colour(int c) const { return {c}; }

    int levelColour(const QString &level) const {
        if (level == "fail" || level == "ERROR" || level == "CRIT" || level == "FATAL")
            return pal.red;
        if (level == "warn" || level == "WARN" || level == "off")
            return pal.yellow;
        if (level == "ok")
            return pal.green;
        return pal.faint();
    }

    bool pending(const QString &part) const { return snap.pending.contains(part); }

    // A box's title with its key, as rumb-style dashboards number them.
    static QString titled(int key, const QString &title) {
        return key > 0 ? Screen::superscript(key) + title : title;
    }

    // ------------------------------------------------------------ header & footer

    void header() {
        int x = s.put(0, 0, "omadamn", bold(pal.foreground));
        x = s.put(x, 0, " " + snap.omacraftVersion, muted());
        x = s.put(x, 0, " · ", faint());
        x = s.put(x, 0, snap.host.isEmpty() ? QString("this machine") : snap.host, soft());
        x = s.put(x, 0, " · Omarchy", muted());
        if (!snap.themeName.isEmpty()) {
            x = s.put(x, 0, "  ", muted());
            s.put(x, 0, snap.themeName, colour(pal.accent));
        }
        QString right;
        Style style = muted();
        if (!state.toast.isEmpty()) {
            right = state.toast;
            style = colour(pal.accent);
        } else if (!snap.pending.isEmpty()) {
            static const QHash<QString, QString> words{{"doctor", "running the doctor"},
                                                       {"plugins", "asking the shell"},
                                                       {"journal", "reading the journal"},
                                                       {"crashes", "counting crashes"}};
            QStringList parts;
            for (const char *part : {"plugins", "doctor", "journal", "crashes"})
                if (snap.pending.contains(QString::fromLatin1(part)))
                    parts << words.value(QString::fromLatin1(part));
            right = parts.join(" · ") + "…";
        } else if (snap.scannedAt.isValid()) {
            right = QString("scanned %1 in %2 s").arg(snap.scannedAt.toString("HH:mm")).arg(snap.scanMs / 1000.0, 0, 'f', 1);
        }
        s.putRight(s.width() - 1, 0, right, style);
    }

    void footer() {
        const int y = s.height() - 1;
        const QList<QPair<QString, QString>> keys{
            {"12345", "show/hide"}, {"Tab", "focus"}, {"↑↓", "select"}, {"PgUp/PgDn", "page"},
            {"Enter", "open"}, {"c", "copy"}, {"e", "export"}, {"r", "rescan"}, {"q", "quit"}};
        int x = 0;
        for (const auto &key : keys) {
            if (x + key.first.size() + key.second.size() + 4 > s.width())
                break;
            x = s.put(x, y, key.first, bold(pal.soft()));
            x = s.put(x, y, " " + key.second + "   ", muted());
        }
    }

    // ------------------------------------------------------------ instruments

    struct Rect { int x, y, w, h; };

    QList<Rect> columns(int y, int h, int count, int gap) const {
        QList<Rect> out;
        const int total = s.width() - 2;
        const int width = (total - gap * (count - 1)) / count;
        int x = 1;
        for (int i = 0; i < count; ++i) {
            const int w = i == count - 1 ? total + 1 - x : width;
            out << Rect{x, y, w, h};
            x += w + gap;
        }
        return out;
    }

    void loading(const Rect &r, const QString &what) {
        s.put(r.x + 2, r.y + 3, what, muted(), r.w - 4);
    }

    // A grid of squares; lit[i] says the colour of square i, or -1 for unlit.
    void dots(int x, int y, int cols, int rows, const QList<int> &lit) {
        for (int row = 0; row < rows; ++row)
            for (int col = 0; col < cols; ++col) {
                const int i = row * cols + col;
                const int c = i < lit.size() && lit[i] >= 0 ? lit[i] : pal.shade(0.14);
                s.set(x + col * 2, y + row, U'■', colour(c));
            }
    }

    void pluginsInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), titled(1, "PLUGINS"), soft(), "1 ■ = 1 plugin", faint());
        if (pending("plugins") && snap.plugins.isEmpty())
            return loading(r, "asking the shell…");
        const int cols = qMax(1, (r.w - 3) / 2), rows = qMax(1, r.h - 7);
        QList<int> lit;
        const int shown = int(std::ceil(snap.plugins.size() * ease(state.intro)));
        for (int i = 0; i < shown && i < snap.plugins.size(); ++i)
            lit << levelColour(levelOf(snap.plugins[i]));
        dots(r.x + 2, r.y + 3, cols, rows, lit);
        int off = 0;
        for (const auto &p : snap.plugins)
            off += p.installed && !p.enabled && !p.broken;
        int x = r.x + 2;
        const int y = r.y + r.h - 3;
        auto count = [&](int n, const QString &word, int c) {
            x = s.put(x, y, QString::number(n), bold(n > 0 ? c : pal.muted()));
            x = s.put(x, y, " " + word + " ", muted());
        };
        count(snap.pluginsOn(), "on", pal.green);
        count(off, "off", pal.yellow);
        if (x + 8 < r.x + r.w)
            count(snap.pluginsBroken(), "broken", pal.red);
    }

    void warningsInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), "WARNINGS / DAY", soft(), {}, faint());
        if (pending("journal"))
            return loading(r, "reading the journal…");
        const int days = std::min<int>(Snapshot::kDays, (r.w - 3) / 2);
        const int rows = qMax(1, r.h - 7);
        int peak = 1;
        for (int i = Snapshot::kDays - days; i < Snapshot::kDays; ++i)
            peak = qMax(peak, snap.warningsPerDay.value(i));
        const int scale = qMax(1, int(std::ceil(double(peak) / rows)));
        const double grow = ease(state.intro);
        for (int d = 0; d < days; ++d) {
            const int day = Snapshot::kDays - days + d;
            const int count = snap.warningsPerDay.value(day);
            const int lit = int(std::ceil(std::ceil(double(count) / scale) * grow));
            const bool crash = snap.crashesPerDay.value(day) > 0;
            for (int row = 0; row < rows; ++row) {
                const bool on = rows - row <= lit;
                const int c = on ? (crash ? pal.red : mix(pal.accent, pal.foreground, 0.25)) : pal.shade(0.14);
                s.set(r.x + 2 + d * 2, r.y + 3 + row, U'■', colour(c));
            }
            if (crash)
                s.set(r.x + 2 + d * 2, r.y + 3 + rows, U'▼', colour(pal.red));
        }
        int x = s.put(r.x + 2, r.y + r.h - 3, "■", colour(mix(pal.accent, pal.foreground, 0.25)));
        x = s.put(x, r.y + r.h - 3, " warnings  ", muted());
        x = s.put(x, r.y + r.h - 3, "▼", colour(pal.red));
        s.put(x, r.y + r.h - 3, " crash", muted(), r.x + r.w - 2 - x);
        s.put(r.x + 2, r.y + r.h - 1, QString(" 1 ■ ≤ %1 warning%2 ").arg(scale).arg(scale == 1 ? "" : "s"), faint(),
              r.w - 4);
    }

    void sinceInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), "SINCE UPDATE", soft(), "1 ■ = 1 day", faint());
        if (!snap.installedAt.isValid()) {
            s.put(r.x + 2, r.y + 3, "not from a package", soft(), r.w - 4);
            s.put(r.x + 2, r.y + 5, "running a source build", muted(), r.w - 4);
            s.put(r.x + 2, r.y + 6, "omacraft " + snap.omacraftVersion, muted(), r.w - 4);
            return;
        }
        const qint64 seconds = qMax<qint64>(0, now - snap.installedAt.toSecsSinceEpoch());
        const int days = int(seconds / 86400), hours = int(seconds % 86400 / 3600);
        const int shownDays = int(std::lround(days * ease(state.intro)));
        const int w = s.bigNumber(r.x + 2, r.y + 3, QString::number(shownDays), bold(pal.foreground));
        s.put(r.x + 3 + w, r.y + 5, QString("days %1 h").arg(hours), muted(), r.w - 5 - w);
        const int cols = qMax(1, (r.w - 3) / 2);
        const int rows = r.h >= 13 ? 2 : 1;
        QList<int> lit;
        for (int i = 0; i < qMin(shownDays, cols * rows); ++i)
            lit << pal.soft();
        dots(r.x + 2, r.y + 7, cols, rows, lit);
        const int y = r.y + 7 + rows + 1;
        if (y < r.y + r.h - 1)
            s.put(r.x + 2, y, "on " + snap.installedAt.toString("MM-dd HH:mm"), soft(), r.w - 4);
        if (y + 1 < r.y + r.h - 1)
            s.put(r.x + 2, y + 1, snap.packageVersion, muted(), r.w - 4);
    }

    void cachesInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), "CACHES", soft(), {}, faint());
        QList<CacheRow> rows = snap.caches;
        std::sort(rows.begin(), rows.end(), [](const CacheRow &a, const CacheRow &b) { return a.bytes > b.bytes; });
        const int fit = qMax(0, r.h - 7);
        int y = r.y + 3;
        for (int i = 0; i < rows.size() && i < fit; ++i, ++y) {
            s.put(r.x + 2, y, rows[i].name, muted(), r.w - 12);
            s.putRight(r.x + r.w - 3, y, View::bytes(rows[i].bytes), bold(rows[i].freeable ? pal.soft() : pal.foreground));
        }
        const qint64 total = snap.cacheBytes(), freeable = snap.freeableBytes();
        const int barWidth = (r.w - 3) / 2;
        const int free = total > 0 ? int(std::lround(barWidth * double(freeable) / total * ease(state.intro))) : 0;
        for (int i = 0; i < barWidth; ++i)
            s.set(r.x + 2 + i * 2, r.y + r.h - 4, U'■', colour(i >= barWidth - free ? pal.yellow : pal.soft()));
        int x = s.put(r.x + 2, r.y + r.h - 3, View::bytes(freeable), colour(pal.yellow));
        s.put(x, r.y + r.h - 3, " freeable", colour(pal.yellow), r.x + r.w - 2 - x);
        x = s.put(r.x + 2, r.y + r.h - 1, " ■", colour(pal.soft()));
        x = s.put(x, r.y + r.h - 1, " kept ", faint());
        x = s.put(x, r.y + r.h - 1, "■", colour(pal.yellow));
        s.put(x, r.y + r.h - 1, " freeable ", faint());
    }

    QString checkValue(const QString &prefix) const {
        for (const auto &check : snap.checks)
            if (check.text.startsWith(prefix))
                return check.text.mid(prefix.size()).trimmed();
        return {};
    }

    QString machineValue(const QString &key) const {
        for (const auto &pair : snap.machine)
            if (pair.first == key)
                return pair.second;
        return {};
    }

    void machineInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), "MACHINE", soft(), "omacraft-doctor", faint());
        if (pending("doctor") && snap.machine.isEmpty())
            return loading(r, "running the doctor…");
        if (!snap.doctorFound) {
            s.put(r.x + 2, r.y + 3, "omacraft-doctor", soft(), r.w - 4);
            s.put(r.x + 2, r.y + 4, "isn't installed", muted(), r.w - 4);
            return;
        }
        QString shell = checkValue("Omarchy shell");
        shell.remove('(').remove(')');
        QString quickshell = machineValue("Shell").section(' ', 1, 1).section('.', 0, 2);
        QString qt = machineValue("Qt").section(' ', 1, 1).section('-', 0, 0);
        const QList<QPair<QString, QString>> rows{
            {"hyprland", checkValue("Hyprland").section(' ', 0, 0)},
            {"omarchy", shell},
            {"quickshell", quickshell},
            {"qt", qt},
            {"kernel", machineValue("Kernel").section('-', 0, 0)},
            {"helpers", QString("%1 of %2").arg(snap.helpersInstalled).arg(snap.helpersTotal)},
            {"package", snap.packageVersion.isEmpty() ? QString("none") : snap.packageVersion},
        };
        int y = r.y + 3;
        for (const auto &row : rows) {
            if (y >= r.y + r.h - 2)
                break;
            s.put(r.x + 2, y, row.first, muted());
            int c = pal.foreground;
            if (row.first == "helpers" && snap.helpersInstalled < snap.helpersTotal)
                c = pal.yellow;
            const int room = r.w - 5 - int(row.first.size());
            s.putRight(r.x + r.w - 3, y, Screen::elide(row.second.isEmpty() ? QString("—") : row.second, room), bold(c));
            ++y;
        }
    }

    void verdictInstrument(const Rect &r) {
        s.box(r.x, r.y, r.w, r.h, border(), "VERDICT", soft(), {}, faint());
        if (pending("doctor") && snap.checks.isEmpty())
            return loading(r, "running the doctor…");
        auto sectionLevel = [&](const QString &section, QString *value) {
            int fails = 0, warns = 0, total = 0;
            for (const auto &c : snap.checks) {
                if (c.section != section)
                    continue;
                ++total;
                fails += c.level == "fail";
                warns += c.level == "warn";
            }
            if (fails) {
                *value = QString("%1 failing").arg(fails);
                return QString("fail");
            }
            if (warns) {
                *value = QString("%1 to look at").arg(warns);
                return QString("warn");
            }
            *value = total ? QString("all %1 ok").arg(total) : QString("—");
            return QString("ok");
        };
        struct Line { QString label, level, value; };
        QList<Line> lines;
        QString value;
        QString level = sectionLevel("Needed", &value);
        lines << Line{"needed", level, value};
        level = sectionLevel("Optional", &value);
        lines << Line{"optional", level, value};
        const int broken = snap.pluginsBroken();
        lines << Line{"plugins", broken ? "fail" : "ok", broken ? QString("%1 broken").arg(broken) : QString("linked")};
        lines << Line{"shell", snap.shellRunning ? "ok" : "fail", snap.shellRunning ? "answering" : "not answering"};
        lines << Line{"helpers", snap.helpersInstalled == snap.helpersTotal ? "ok" : "warn",
                      snap.helpersInstalled == snap.helpersTotal ? QString("installed")
                                                                 : QString("%1 missing").arg(snap.helpersTotal - snap.helpersInstalled)};
        lines << Line{"crashes", snap.crashes.isEmpty() ? "ok" : "warn",
                      snap.crashes.isEmpty() ? QString("none") : QString("%1 in %2 d").arg(snap.crashes.size()).arg(Snapshot::kDays)};
        int ours = 0;
        for (const auto &p : snap.problems)
            ours += p.ours ? p.count : 0;
        lines << Line{"warnings", ours ? "warn" : "ok", ours ? QString("%1 ours").arg(ours) : QString("none ours")};
        int y = r.y + 3;
        for (const auto &line : lines) {
            if (y >= r.y + r.h - 3)
                break;
            s.put(r.x + 2, y, "●", colour(levelColour(line.level)));
            s.put(r.x + 4, y, line.label, muted());
            s.putRight(r.x + r.w - 3, y, Screen::elide(line.value, r.w - 7 - int(line.label.size())),
                       colour(line.level == "ok" ? pal.soft() : levelColour(line.level)));
            ++y;
        }
        const QString health = snap.health();
        const QString badge = health == "fail" ? " FIX FIRST " : health == "warn" ? " LOOK FIRST " : " ALL CLEAR ";
        const int bg = levelColour(health);
        if (snap.pending.isEmpty())
            s.put(r.x + 2, r.y + r.h - 3, badge, Style{luminance(bg) > 140 ? pal.background : 0xffffff, bg, true});
        int x = s.put(r.x + 2, r.y + r.h - 1, " ●", colour(pal.red));
        x = s.put(x, r.y + r.h - 1, " act ", faint());
        x = s.put(x, r.y + r.h - 1, "●", colour(pal.yellow));
        x = s.put(x, r.y + r.h - 1, " look ", faint());
        x = s.put(x, r.y + r.h - 1, "●", colour(pal.green));
        s.put(x, r.y + r.h - 1, " ok ", faint());
    }

    // ------------------------------------------------------------ the middle

    struct GroupInfo {
        int on = 0, total = 0, warnings = 0, problems = 0;
        QString detail;
        QString detailLevel;
    };

    GroupInfo groupInfo(const Group &group) const {
        GroupInfo info;
        const PluginRow *worst = nullptr;
        for (const auto &p : snap.plugins) {
            if (!group.ids.contains(p.id))
                continue;
            ++info.total;
            info.on += p.enabled;
            info.warnings += p.warnings;
            if (p.broken)
                worst = &p;
            else if (!worst && p.warnings > 0)
                worst = &p;
            else if (worst && !worst->broken && p.warnings > worst->warnings)
                worst = &p;
        }
        for (const auto &problem : snap.problems)
            info.problems += group.ids.contains(problem.owner);
        if (worst && worst->broken) {
            info.detail = worst->id + " · broken link";
            info.detailLevel = "fail";
        } else if (worst) {
            info.detail = QString("%1 · %2 warnings").arg(worst->id).arg(worst->warnings);
            info.detailLevel = "warn";
        } else if (info.total == 0) {
            info.detail = "none installed";
            info.detailLevel = "none";
        } else {
            info.detail = QString("%1 plugin%2 quiet ✓").arg(info.total).arg(info.total == 1 ? "" : "s");
            info.detailLevel = "ok";
        }
        return info;
    }

    // One subsystem: its line, its detail and a rule under them. Returns the
    // row its rule is on, for the wiring.
    int group(const Group &g, int x, int y, int w, bool right) {
        const GroupInfo info = groupInfo(g);
        QString line = QString(" · %1 on · %2 warn").arg(info.on).arg(info.warnings);
        const QString badge = info.problems > 0 ? QString(" %1 ").arg(info.problems) : QString();
        const int length = int(g.name.size() + line.size() + (badge.isEmpty() ? 0 : badge.size() + 1));
        int cx = right ? x + 1 : x + w - 1 - length;
        cx = s.put(cx, y, g.name, bold(pal.foreground));
        cx = s.put(cx, y, line, muted());
        if (!badge.isEmpty())
            s.put(cx + 1, y, badge, Style{pal.background, mix(pal.accent, pal.foreground, 0.35), true});
        const int detailColour = info.detailLevel == "ok" ? pal.soft() : levelColour(info.detailLevel);
        const QString detail = Screen::elide(info.detail, w - 2);
        if (right)
            s.put(x + 1, y + 2, detail, colour(detailColour));
        else
            s.putRight(x + w - 2, y + 2, detail, colour(detailColour));
        s.hline(x, y + 1, w, faint());
        s.hline(x, y + 3, w, faint());
        return y + 3;
    }

    void middle(int top, int bottom, const QList<Rect> &instruments) {
        const int height = bottom - top + 1;
        if (height < 6)
            return;
        const int side = std::clamp(s.width() / 4 - 2, 30, 38);
        const int leftEnd = side;                 // first column right of the left groups
        const int rightStart = s.width() - side;  // first column of the right groups
        const Style wire = faint();

        // The groups, centred on each side, with a spine joining their rules.
        auto column = [&](const QList<Group> &groups, bool right) {
            // Below the instruments' wiring, which runs along the second row.
            const int needed = int(groups.size()) * 5 - 1;
            int y = top + qMax(2, (height - needed) / 2);
            QList<int> rules;
            for (const Group &g : groups) {
                if (y + 3 > bottom)
                    break;
                rules << group(g, right ? rightStart : 0, y, side, right);
                y += 5;
            }
            if (rules.isEmpty())
                return 0;
            const int spine = right ? rightStart - 3 : leftEnd + 2;
            for (int rule : rules) {
                s.hline(right ? spine + 1 : leftEnd, rule, 2, wire);
                s.set(right ? rightStart - 1 : leftEnd - 1, rule, U'■', wire);
            }
            s.vline(spine, rules.first(), rules.last() - rules.first() + 1, wire);
            s.set(spine, rules.first(), right ? U'┌' : U'┐', wire);
            s.set(spine, rules.last(), right ? U'└' : U'┘', wire);
            const int joint = (rules.first() + rules.last()) / 2;
            if (rules.size() > 1)
                s.set(spine, joint, right ? U'┤' : U'├', wire);
            return joint;
        };
        int leftJoint = 0, rightJoint = 0;
        if (state.visible[1]) {
            leftJoint = column(kLeftGroups, false);
            rightJoint = column(kRightGroups, true);
        }

        // The logo, as big as the middle takes.
        const int centreStart = state.visible[1] ? leftEnd + 4 : 1;
        const int centreEnd = state.visible[1] ? rightStart - 5 : s.width() - 2;
        const int centreWidth = centreEnd - centreStart + 1;
        const QStringList &logo = centreWidth >= int(kLogoBig.first().toUcs4().size()) + 2 && height >= 11 ? kLogoBig : kLogoSmall;
        const int logoWidth = int(logo.first().toUcs4().size());
        const int logoHeight = int(logo.size());
        const int below = 3;
        const int logoX = centreStart + (centreWidth - logoWidth) / 2;
        const int logoY = top + qMax(2, (height - logoHeight - below) / 2);

        // The instruments feed a bus that drops into the logo.
        if (!instruments.isEmpty()) {
            const int bus = top + 1;
            const int first = instruments.first().x + instruments.first().w / 2;
            const int last = instruments.last().x + instruments.last().w / 2;
            s.hline(first, bus, last - first + 1, wire);
            for (int i = 0; i < instruments.size(); ++i) {
                const int x = instruments[i].x + instruments[i].w / 2;
                s.set(x, top, U'│', wire);
                s.set(x, bus, i == 0 ? U'└' : i == instruments.size() - 1 ? U'┘' : U'┴', wire);
            }
            const int drop = logoX + logoWidth / 2;
            s.set(drop, bus, U'┬', wire);
            s.vline(drop, bus + 1, qMax(0, logoY - bus - 2), wire);
        }
        if (leftJoint)
            s.hline(leftEnd + 3, leftJoint, qMax(0, logoX - leftEnd - 5), wire);
        if (rightJoint)
            s.hline(logoX + logoWidth + 2, rightJoint, qMax(0, rightStart - 3 - logoX - logoWidth - 2), wire);

        // Accent to a second hue across the letters, swept in on opening and
        // then catching the light now and then.
        const int to = pal.magenta != pal.accent ? pal.magenta : pal.blue;
        const double reveal = ease(state.intro) * (logoWidth + 2);
        const double band = std::fmod(state.clock * 9.0, logoWidth + 60.0) - 20.0;
        for (int row = 0; row < logoHeight; ++row) {
            const QList<uint> codes = logo[row].toUcs4();
            for (int col = 0; col < codes.size(); ++col) {
                if (codes[col] == ' ' || col > reveal)
                    continue;
                int c = mix(pal.accent, to, double(col) / qMax(1, logoWidth - 1));
                if (state.intro >= 1.0) {
                    const double d = std::abs(col - row * 0.6 - band);
                    if (d < 4)
                        c = mix(c, pal.foreground, 0.55 * (1 - d / 4));
                } else if (col > reveal - 2) {
                    c = pal.foreground;
                }
                s.set(logoX + col, logoY + row, char32_t(codes[col]), Style{c, -1, codes[col] == 0x2588});
            }
        }
        const QString caption = "OmaCraft diagnostics · " + (snap.omacraftVersion.isEmpty() ? QString("dev") : snap.omacraftVersion);
        s.put(centreStart + (centreWidth - int(caption.size())) / 2, logoY + logoHeight + 1, caption, muted());
        // The theme, as swatches.
        const QList<int> swatches{pal.accent, pal.red, pal.yellow, pal.green, pal.cyan, pal.blue, pal.magenta, pal.foreground};
        const int swatchX = centreStart + (centreWidth - int(swatches.size()) * 2 + 1) / 2;
        for (int i = 0; i < swatches.size(); ++i)
            s.set(swatchX + i * 2, logoY + logoHeight + 2, U'■', colour(swatches[i]));
    }

    // ------------------------------------------------------------ the lists

    void list(const Rect &r, Pane pane, int key) {
        const bool focused = state.focus == pane;
        const Style edge = focused ? colour(pal.soft()) : border();
        QString title, legend, header;
        const int rows = View::rowCount(snap, pane);
        const int index = int(pane);
        switch (pane) {
        case Pane::Plugins: {
            int off = 0;
            for (const auto &p : snap.plugins)
                off += p.installed && !p.enabled && !p.broken;
            title = QString("PLUGINS · %1 on · %2 off · %3 broken").arg(snap.pluginsOn()).arg(off).arg(snap.pluginsBroken());
            legend = "sorted as OmaCraft lists them";
            break;
        }
        case Pane::Problems: {
            QSet<QString> owners;
            for (const auto &p : snap.problems)
                owners.insert(p.owner);
            title = QString("PROBLEMS · %1 sources · %2 days").arg(owners.size()).arg(Snapshot::kDays);
            legend = "OmaCraft's first · bars on a log scale";
            break;
        }
        case Pane::Events:
            title = state.following ? "LIVE EVENTS · following" : "LIVE EVENTS";
            legend = "shell warnings + omacraft · newest first";
            break;
        }
        s.box(r.x, r.y, r.w, r.h, edge, titled(key, title), focused ? bold(pal.foreground) : soft());
        const int inner = r.w - 4;
        const int x = r.x + 2;
        const int headerY = r.y + 3;
        const int firstRow = r.y + 4;
        const int visibleRows = qMax(0, r.h - 6);

        const QString waiting = pane == Pane::Plugins ? "plugins" : "journal";
        if (pending(waiting) && rows == 0) {
            s.put(x, headerY, pane == Pane::Plugins ? "asking the shell…" : "reading the journal…", muted(), inner);
            return;
        }
        if (rows == 0) {
            s.put(x, headerY, pane == Pane::Events ? "nothing in the journal yet" : "nothing to show", muted(), inner);
        }

        // Column positions, from the right.
        const int top = std::clamp(state.top[index], 0, qMax(0, rows - visibleRows));
        const int selected = std::clamp(state.selected[index], 0, qMax(0, rows - 1));
        switch (pane) {
        case Pane::Plugins: {
            // The id gets what the state, source and warnings columns leave.
            const int warnX = x + inner - 4, sourceX = warnX - 9;
            const int stateX = x + 3 + std::clamp(sourceX - x - 3 - 11, 8, 26) + 1;
            if (rows) {
                s.put(x, headerY, "   plugin", muted());
                s.put(stateX, headerY, "state", muted());
                s.put(sourceX, headerY, "source", muted());
                s.putRight(x + inner - 1, headerY, "warn", muted());
            }
            for (int i = 0; i < visibleRows && top + i < rows; ++i) {
                const PluginRow &p = snap.plugins[top + i];
                const int y = firstRow + i;
                const bool sel = focused && top + i == selected;
                if (sel)
                    s.fill(x - 1, y, inner + 2, 1, U' ', Style{-1, pal.selection});
                const int bg = sel ? pal.selection : -1;
                s.put(x, y, "■", Style{levelColour(levelOf(p)), bg});
                s.put(x + 3, y, p.id, Style{pal.foreground, bg, sel}, stateX - x - 4);
                s.put(stateX, y, Screen::elide(p.state, sourceX - stateX - 1), Style{pal.soft(), bg});
                s.put(sourceX, y, p.source.isEmpty() ? QString("—") : p.source, Style{pal.muted(), bg});
                s.putRight(x + inner - 1, y, QString::number(p.warnings),
                           Style{p.warnings ? pal.yellow : pal.faint(), bg, p.warnings > 0});
            }
            break;
        }
        case Pane::Problems: {
            const int ownerWidth = qMin(20, inner / 4);
            if (rows) {
                s.put(x, headerY, "count", muted());
                s.put(x + 16, headerY, "subject · owner", muted());
            }
            for (int i = 0; i < visibleRows && top + i < rows; ++i) {
                const Problem &p = snap.problems[top + i];
                const int y = firstRow + i;
                const bool sel = focused && top + i == selected;
                const int bg = sel ? pal.selection : -1;
                if (sel)
                    s.fill(x - 1, y, inner + 2, 1, U' ', Style{-1, bg});
                s.putRight(x + 4, y, QString::number(p.count), Style{pal.foreground, bg, true});
                const int bars = qMax(1, qMin(8, int(std::lround(std::log2(double(p.count) + 1)))));
                s.put(x + 6, y, QString(bars, QChar(0x25A0)), Style{levelColour(p.level), bg});
                const int subjectWidth = inner - 16 - ownerWidth - 1;
                s.put(x + 16, y, Screen::elide(p.subject, subjectWidth), Style{pal.soft(), bg});
                s.putRight(x + inner - 1, y, Screen::elide(p.owner, ownerWidth),
                           Style{p.ours ? pal.accent : pal.muted(), bg, p.ours});
            }
            break;
        }
        case Pane::Events: {
            if (rows) {
                s.put(x, headerY, "time", muted());
                s.put(x + 10, headerY, "source", muted());
                s.put(x + 28, headerY, "message", muted());
            }
            for (int i = 0; i < visibleRows && top + i < rows; ++i) {
                const Event &e = snap.events[top + i];
                const int y = firstRow + i;
                const bool sel = focused && top + i == selected;
                const int bg = sel ? pal.selection : -1;
                if (sel)
                    s.fill(x - 1, y, inner + 2, 1, U' ', Style{-1, bg});
                s.put(x, y, QDateTime::fromSecsSinceEpoch(e.time).toString("HH:mm:ss"), Style{pal.muted(), bg});
                s.put(x + 10, y, Screen::elide(e.source, 17), Style{pal.soft(), bg});
                // Warnings are the shell's everyday noise; worse stands out.
                const bool loud = e.level == "ERROR" || e.level == "CRIT" || e.level == "FATAL";
                s.put(x + 28, y, Screen::elide(e.message, inner - 28), Style{loud ? pal.red : pal.soft(), bg});
            }
            break;
        }
        }
        const int bottom = r.y + r.h - 2;
        s.put(x, bottom, legend, muted(), inner - 10);
        if (rows)
            s.putRight(x + inner - 1, bottom, QString("%1 of %2").arg(selected + 1).arg(rows), muted());
    }

    // ------------------------------------------------------------ the detail window

    void detail() {
        const int w = qMin(s.width() - 8, 116);
        const int bodyRows = qMin(int(state.detailLines.size()), s.height() - 10);
        const int h = qMax(6, bodyRows + 5);
        const int x = (s.width() - w) / 2, y = (s.height() - h) / 2;
        s.box(x, y, w, h, colour(pal.accent), state.detailTitle, bold(pal.foreground));
        const int top = std::clamp(state.detailTop, 0, qMax(0, int(state.detailLines.size()) - bodyRows));
        for (int i = 0; i < bodyRows; ++i) {
            const QString line = state.detailLines.value(top + i);
            // "label: value" lines show their label muted.
            const int colon = line.indexOf(": ");
            if (colon > 0 && colon < 14 && !line.startsWith(' ')) {
                const int after = s.put(x + 2, y + 3 + i, line.left(colon + 1), muted());
                s.put(after, y + 3 + i, line.mid(colon + 1), text(), w - 4 - (after - x - 2));
            } else {
                s.put(x + 2, y + 3 + i, line, soft(), w - 4);
            }
        }
        s.put(x + 2, y + h - 1, " esc close · c copy · ↑↓ scroll ", faint(), w - 4);
    }

    // ------------------------------------------------------------ everything

    bool all() {
        s.clear();
        if (s.width() < View::kMinWidth || s.height() < View::kMinHeight) {
            const QString need = QString("OmaDamn needs a terminal of at least %1×%2").arg(View::kMinWidth).arg(View::kMinHeight);
            const QString have = QString("this one is %1×%2: make the window bigger, or q to quit").arg(s.width()).arg(s.height());
            s.put(qMax(0, (s.width() - int(need.size())) / 2), s.height() / 2 - 1, need, bold(pal.foreground));
            s.put(qMax(0, (s.width() - int(have.size())) / 2), s.height() / 2, have, muted());
            return false;
        }
        header();
        footer();
        const int instHeight = state.visible[0] ? (s.height() >= 44 ? 14 : 12) : 0;
        const bool anyList = state.visible[2] || state.visible[3] || state.visible[4];
        const int listHeight = anyList ? listHeightFor(s.height(), state) : 0;
        QList<Rect> instruments;
        if (instHeight) {
            instruments = columns(1, instHeight, 6, 1);
            pluginsInstrument(instruments[0]);
            warningsInstrument(instruments[1]);
            sinceInstrument(instruments[2]);
            cachesInstrument(instruments[3]);
            machineInstrument(instruments[4]);
            verdictInstrument(instruments[5]);
        }
        const int listTop = s.height() - 1 - listHeight;
        middle(1 + instHeight, listTop - 1, instruments);
        if (anyList) {
            QList<QPair<Pane, int>> shown;
            for (int i = 2; i < 5; ++i)
                if (state.visible[i])
                    shown << qMakePair(Pane(i - 2), i + 1);
            const QList<Rect> boxes = columns(listTop, listHeight, int(shown.size()), 1);
            for (int i = 0; i < shown.size(); ++i)
                list(boxes[i], shown[i].first, shown[i].second);
        }
        if (state.detailOpen)
            detail();
        return true;
    }
};

} // namespace

// ------------------------------------------------------------------ Palette

int Palette::shade(double amount) const { return mix(background, foreground, amount); }

QString Palette::currentPath(const QString &home) {
    const QString state = qEnvironmentVariable("XDG_STATE_HOME", home + "/.local/state");
    for (const QString &path : {state + "/omarchy/current/theme/colors.toml", home + "/.config/omarchy/current/theme/colors.toml"})
        if (QFile::exists(path))
            return path;
    return {};
}

Palette Palette::read(const QString &colorsToml) {
    Palette palette;
    QFile file(colorsToml);
    if (colorsToml.isEmpty() || !file.open(QIODevice::ReadOnly))
        return palette;
    palette.source = colorsToml;
    static const QRegularExpression line(R"re(^\s*([a-z_0-9]+)\s*=\s*"#([0-9a-fA-F]{6})")re", QRegularExpression::MultilineOption);
    QHash<QString, int> values;
    auto it = line.globalMatch(QString::fromUtf8(file.readAll()));
    while (it.hasNext()) {
        const auto match = it.next();
        values.insert(match.captured(1), match.captured(2).toInt(nullptr, 16));
    }
    auto take = [&](const char *key, int &into) {
        if (values.contains(key))
            into = values.value(key);
    };
    take("foreground", palette.foreground);
    take("background", palette.background);
    take("accent", palette.accent);
    take("red", palette.red);
    take("yellow", palette.yellow);
    take("green", palette.green);
    take("blue", palette.blue);
    take("magenta", palette.magenta);
    take("cyan", palette.cyan);
    take("selection", palette.selection);
    // Older themes name colours color0..color15 instead.
    if (!values.contains("red"))
        take("color1", palette.red);
    if (!values.contains("green"))
        take("color2", palette.green);
    if (!values.contains("yellow"))
        take("color3", palette.yellow);
    if (!values.contains("selection"))
        palette.selection = palette.shade(0.16);
    return palette;
}

// ------------------------------------------------------------------ View

bool View::paint(Screen &screen, const Snapshot &snapshot, const ViewState &state, const Palette &palette) {
    Painter painter{screen, snapshot, state, palette};
    return painter.all();
}

int View::listRows(int height, const ViewState &state) { return qMax(1, listHeightFor(height, state) - 6); }

int View::rowCount(const Snapshot &snapshot, Pane pane) {
    switch (pane) {
    case Pane::Plugins:
        return int(snapshot.plugins.size());
    case Pane::Problems:
        return int(snapshot.problems.size());
    case Pane::Events:
        return int(snapshot.events.size());
    }
    return 0;
}

QPair<QString, QStringList> View::details(const Snapshot &snapshot, Pane pane, int row) {
    QStringList lines;
    switch (pane) {
    case Pane::Plugins: {
        if (row < 0 || row >= snapshot.plugins.size())
            return {};
        const PluginRow &p = snapshot.plugins[row];
        lines << "name: " + p.name << "id: " + p.id << "state: " + p.state
              << "source: " + (p.source.isEmpty() ? QString("—") : p.source)
              << "version: " + (p.version.isEmpty() ? QString("—") : p.version)
              << "folder: " + (p.dir.isEmpty() ? QString("—") : p.dir);
        if (!p.linkTarget.isEmpty())
            lines << "links to: " + p.linkTarget;
        lines << QString("warnings: %1 in %2 days").arg(p.warnings).arg(Snapshot::kDays) << "";
        int shown = 0;
        for (const Problem &problem : snapshot.problems) {
            if (problem.owner != p.id)
                continue;
            lines << QString("  %1×  %2").arg(problem.count, 4).arg(problem.subject);
            if (++shown == 12)
                break;
        }
        if (!shown)
            lines << "  Nothing from it in the shell's journal.";
        return {p.name.isEmpty() ? p.id : p.name, lines};
    }
    case Pane::Problems: {
        if (row < 0 || row >= snapshot.problems.size())
            return {};
        const Problem &p = snapshot.problems[row];
        lines << "owner: " + p.owner + (p.ours ? "  (an OmaCraft plugin)" : "") << "level: " + p.level
              << QString("count: %1 in %2 days").arg(p.count).arg(Snapshot::kDays)
              << "last seen: " + QDateTime::fromSecsSinceEpoch(p.last).toString("yyyy-MM-dd HH:mm:ss") << ""
              << p.subject << "" << "newest lines:";
        for (const QString &sample : p.samples)
            lines << "  " + sample;
        lines << "" << "journalctl --user -t omarchy-shell -g '" + QString(p.subject).left(40).replace('\'', '.') + "'";
        return {"Problem · " + p.owner, lines};
    }
    case Pane::Events: {
        if (row < 0 || row >= snapshot.events.size())
            return {};
        const Event &e = snapshot.events[row];
        lines << "time: " + QDateTime::fromSecsSinceEpoch(e.time).toString("yyyy-MM-dd HH:mm:ss") << "source: " + e.source
              << "level: " + e.level << "";
        // Wrapped at the window's width by the painter's clipping; split
        // long messages here so none of it is lost.
        QString message = e.message;
        while (message.size() > 100) {
            int cut = message.lastIndexOf(' ', 100);
            if (cut < 40)
                cut = 100;
            lines << message.left(cut);
            message = message.mid(cut).trimmed();
        }
        lines << message;
        return {"Event · " + e.source, lines};
    }
    }
    return {};
}

QString View::bytes(qint64 bytes) {
    if (bytes < 0)
        return "—";
    if (bytes < 1024)
        return QString("%1 B").arg(bytes);
    const char *units[] = {"KiB", "MiB", "GiB", "TiB"};
    double value = bytes / 1024.0;
    int unit = 0;
    while (value >= 1024 && unit < 3) {
        value /= 1024;
        ++unit;
    }
    return QString("%1 %2").arg(value, 0, 'f', value < 10 ? 1 : 0).arg(units[unit]);
}

QString View::ago(qint64 when, qint64 now) {
    const qint64 seconds = qMax<qint64>(0, now - when);
    if (seconds < 60)
        return "now";
    if (seconds < 3600)
        return QString("%1 min").arg(seconds / 60);
    if (seconds < 86400)
        return QString("%1 h").arg(seconds / 3600);
    return QString("%1 d").arg(seconds / 86400);
}

QString View::report(const Snapshot &s) {
    QString out;
    out += "# OmaDamn report\n\n";
    out += QString("OmaCraft %1 on %2, %3. Health: **%4**.\n\n")
               .arg(s.omacraftVersion, s.host.isEmpty() ? QString("this machine") : s.host,
                    s.scannedAt.toString("yyyy-MM-dd HH:mm"), s.health());
    if (!s.verdict.isEmpty())
        out += "Doctor: " + s.verdict + "\n\n";

    out += "## Checks\n\n";
    if (s.checks.isEmpty())
        out += s.doctorFound ? "The doctor reported nothing.\n" : "omacraft-doctor isn't installed.\n";
    for (const Check &c : s.checks)
        out += QString("- %1 %2 (%3)\n").arg(c.level == "ok" ? "ok  " : c.level, c.text, c.section);

    out += "\n## Plugins\n\n| Plugin | State | Source | Warnings |\n| --- | --- | --- | --- |\n";
    for (const PluginRow &p : s.plugins)
        out += QString("| %1 | %2 | %3 | %4 |\n").arg(p.id, p.state, p.source.isEmpty() ? QString("—") : p.source).arg(p.warnings);

    out += QString("\n## Problems in the shell's journal, %1 days\n\n").arg(Snapshot::kDays);
    if (s.problems.isEmpty())
        out += "None.\n";
    else
        out += "| Count | Level | Owner | Subject |\n| --- | --- | --- | --- |\n";
    for (int i = 0; i < s.problems.size() && i < 40; ++i) {
        const Problem &p = s.problems[i];
        QString subject = p.subject;
        subject.replace('|', "\\|");
        out += QString("| %1 | %2 | %3 | %4 |\n").arg(p.count).arg(p.level, p.owner, subject);
    }

    out += "\n## Crashes\n\n";
    if (s.crashes.isEmpty())
        out += "None.\n";
    for (const Crash &c : s.crashes)
        out += QString("- %1 %2 (signal %3)\n").arg(QDateTime::fromSecsSinceEpoch(c.time).toString("yyyy-MM-dd HH:mm"), c.exe).arg(c.signal);

    out += "\n## Caches\n\n";
    for (const CacheRow &c : s.caches)
        out += QString("- %1: %2%3 (`%4`)\n").arg(c.name, bytes(c.bytes), c.freeable ? ", freeable" : "", c.path);

    if (!s.machine.isEmpty()) {
        out += "\n## This machine\n\n";
        for (const auto &pair : s.machine)
            out += QString("- %1: %2\n").arg(pair.first, pair.second);
    }
    return out;
}

} // namespace Omadamn
