// The key-lighting backend OmaCraft's Key Lights page shares with AlienFlare:
// these are AlienFlare's own tests of effects, layout, lights, palette, scene
// and store, ported so OmaCraft checks its copies too. Left out: the ones for
// AlienFlare's hidraw device and its window theme, which OmaCraft doesn't copy.
// When AlienFlare's tests change, bring the change here as well.

#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "effects.h"
#include "layout.h"
#include "lights.h"
#include "palette.h"
#include "scene.h"
#include "store.h"

namespace {

void writeFile(const QString &path, const QByteArray &content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

// A theme like hyprskin writes: accent, background and the named hues.
QByteArray themeToml() {
    return "accent = \"#51b3fc\"\n"
           "background = \"#091326\"\n"
           "foreground = \"#d8e2f3\"\n"
           "red = \"#f8748a\"\n"
           "orange = \"#f87a58\"\n"
           "green = \"#25c27b\"\n"
           "cyan = \"#48b2df\"\n"
           "blue = \"#76a7e7\"\n"
           "magenta = \"#d67ae8\"\n"
           "brown = \"#7c504c\"\n";
}

double hueGap(const QColor &a, const QColor &b) {
    const double d = std::abs(a.hsvHueF() - b.hsvHueF());
    return std::min(d, 1.0 - d);
}

} // namespace

class LightsTests : public QObject {
    Q_OBJECT

private slots:
    void lightingServiceIsOmacrafts()
    {
        // OmaCraft runs the lighting service itself (omacraft lights-daemon);
        // an AlienFlare daemon still running from before counts as running too.
        QCOMPARE(QString(Lights::kServiceUnit), QString("omacraft-lights.service"));
        QVERIFY(DriverStatus::isLightingProcess("omacraft"));
        QVERIFY(DriverStatus::isLightingProcess("alienflare"));
        QVERIFY(!DriverStatus::isLightingProcess("bash"));
    }

    // --- the keyboard ---

    void layoutMatchesTheConfirmedKeymap() {
        const Layout &layout = Layout::x15();
        QSet<int> seen;
        for (const auto &key : layout.keys()) {
            for (int led : key.leds) {
                QVERIFY2(led >= 0 && led <= 135, qPrintable(key.id));
                QVERIFY2(!seen.contains(led), qPrintable("led used twice: " + key.id));
                seen.insert(led);
            }
        }
        // Spot checks against alienwarectl's KEYMAP.txt.
        auto leds = [&layout](const QString &id) { return layout.keys()[layout.indexOf(id)].leds; };
        QCOMPARE(leds("esc"), QList<int>{0});
        QCOMPARE(leds("backspace"), (QList<int>{34, 35}));
        QCOMPARE(leds("caps"), (QList<int>{60, 61}));
        QCOMPARE(leds("lshift"), (QList<int>{80, 81}));
        QCOMPARE(leds("lsuper"), (QList<int>{102, 103}));
        QCOMPARE(leds("up"), QList<int>{114});
        QCOMPARE(leds("down"), QList<int>{134});
        QVERIFY(leds("space").isEmpty());
    }

    void everyRowIsFifteenUnitsWide() {
        QHash<int, double> right;
        for (const auto &key : Layout::x15().keys())
            right[key.row] = std::max(right.value(key.row), key.x + key.w);
        for (int row = 0; row < Layout::rows; ++row)
            QVERIFY2(qFuzzyCompare(right.value(row), 15.0), qPrintable(QString("row %1").arg(row)));
    }

    void designsAreFifteenBySix() {
        int shapes = 0;
        for (const auto &preset : Effects::patterns()) {
            const QStringList rows = Effects::bitmap(preset.id);
            if (rows.isEmpty())
                continue;
            ++shapes;
            QCOMPARE(rows.size(), 6);
            for (const auto &row : rows)
                QVERIFY2(row.size() == 15, qPrintable(preset.id + ": " + row));
        }
        QVERIFY(shapes >= 8);
    }

    // --- rendering ---

    void everyPresetLightsSomeKeys() {
        Scene scene;
        scene.followTheme = false;
        for (const auto &preset : Effects::patterns()) {
            scene.mode = "pattern";
            scene.pattern = preset.id;
            scene.colors = preset.colors;
            const auto frame = Effects::render(Layout::x15(), scene, ThemePalette{}, 0);
            QSet<QRgb> distinct;
            for (const auto &c : frame)
                distinct.insert(c.rgb());
            QVERIFY2(distinct.size() >= 2, qPrintable(preset.id));
        }
    }

    void animationsMoveAndRepeatExactly() {
        Scene scene;
        scene.mode = "animation";
        scene.followTheme = false;
        for (const auto &preset : Effects::animations()) {
            scene.animation = preset.id;
            scene.colors = preset.colors;
            const auto a = Effects::render(Layout::x15(), scene, ThemePalette{}, 1.0);
            const auto again = Effects::render(Layout::x15(), scene, ThemePalette{}, 1.0);
            QCOMPARE(a, again);
            bool moved = false;
            for (double t : {1.4, 2.3, 3.7, 6.1})
                moved = moved || Effects::render(Layout::x15(), scene, ThemePalette{}, t) != a;
            QVERIFY2(moved, qPrintable(preset.id + " never changes"));
        }
    }

    void scrollingTextDrawsSquareLetters() {
        Scene scene;
        scene.mode = "animation";
        scene.animation = "marquee";
        scene.followTheme = false;
        scene.speed = 1.0;
        // White text, no glow, black background: every key is on or off.
        scene.colors = {QColor("#ffffff"), QColor("#ffffff"), QColor("#000000"), QColor("#000000")};
        QCOMPARE(Scene().marquee, QString("OMACRAFT"));
        const Layout &layout = Layout::x15();
        // The key in a row nearest the middle of the board.
        auto middle = [&layout](int row) {
            int best = -1;
            for (int i = 0; i < layout.keys().size(); ++i) {
                const Key &k = layout.keys()[i];
                if (k.row == row && k.lit() && (best < 0 || std::abs(k.cx() - 7.5) < std::abs(layout.keys()[best].cx() - 7.5)))
                    best = i;
            }
            return best;
        };
        // An "O" scrolled until its middle column sits mid-board (5 keys a
        // second, starting a column off the right edge): a ring with a hollow middle.
        scene.marquee = "o";
        const auto frame = Effects::render(layout, scene, ThemePalette{}, 11.5 / 5.0);
        QCOMPARE(frame[middle(0)].name(), QString("#ffffff"));
        QCOMPARE(frame[middle(4)].name(), QString("#ffffff"));
        QCOMPARE(frame[middle(2)].name(), QString("#000000"));
        // Before it arrives the board is dark.
        scene.marquee = "O";
        for (const QColor &c : Effects::render(layout, scene, ThemePalette{}, 0))
            QCOMPARE(c.name(), QString("#000000"));
        // Nothing drawable, nothing drawn.
        for (const QString &text : {QString(), QString("~~~")}) {
            scene.marquee = text;
            for (double t : {0.5, 2.0, 4.0})
                for (const QColor &c : Effects::render(layout, scene, ThemePalette{}, t))
                    QCOMPARE(c.name(), QString("#000000"));
        }
        // The text is saved with the scene, and kept to 64 characters.
        scene.marquee = QString(80, 'A');
        QCOMPARE(Scene::fromJson(scene.toJson()).marquee.size(), 64);
        scene.marquee = "HYPRSTACK";
        QCOMPARE(Scene::fromJson(scene.toJson()), scene);
    }

    void flashingLettersShowOneLetterAtATimeInTheMiddle() {
        Scene scene;
        scene.mode = "animation";
        scene.animation = "flash";
        scene.followTheme = false;
        scene.speed = 1.0;
        // White letters, black flash and background: every key is on or off.
        scene.colors = {QColor("#ffffff"), QColor("#ffffff"), QColor("#000000"), QColor("#000000")};
        const Layout &layout = Layout::x15();
        auto key = [&layout](const char *id) { return layout.indexOf(id); };
        // Mid-hold of a slot (0.75 s each).
        auto at = [](int letter) { return letter * 0.75 + 0.3; };
        scene.marquee = "OI";
        // "O": a square ring round the middle of the board.
        auto o = Effects::render(layout, scene, ThemePalette{}, at(0));
        // "I": a bar down the middle and nothing at its sides.
        auto i = Effects::render(layout, scene, ThemePalette{}, at(1));
        QVERIFY(o != i);
        // The letters share their place: both light some of the same keys.
        int shared = 0, litO = 0;
        for (int k = 0; k < o.size(); ++k) {
            const bool a = o[k].lightness() > 200, b = i[k].lightness() > 200;
            litO += a && layout.keys()[k].row < 5;
            shared += a && b && layout.keys()[k].row < 5;
            // Nothing lights near the board's ends.
            if (layout.keys()[k].row < 5 && (layout.keys()[k].cx() < 4 || layout.keys()[k].cx() > 11))
                QVERIFY(!a && !b);
        }
        QCOMPARE(litO, 16);                            // a 5x5 ring, one key per column in every row
        QVERIFY(shared > 0);
        // The O's hollow middle is dark, the I's stem is lit.
        QCOMPARE(o[key("g")].name(), QString("#000000"));
        QVERIFY(i[key("h")].lightness() > 200);
        // After the word, a dark pause; past the cycle, it starts again.
        for (const QColor &c : Effects::render(layout, scene, ThemePalette{}, at(2)))
            QCOMPARE(c.name(), QString("#000000"));
        QCOMPARE(Effects::render(layout, scene, ThemePalette{}, at(0) + 4 * 0.75), o);
        // A doubled letter goes dark between its two flashes (the bottom
        // row's progress bar stays).
        scene.marquee = "OO";
        const auto gap = Effects::render(layout, scene, ThemePalette{}, 0.7);
        for (int k = 0; k < gap.size(); ++k)
            if (layout.keys()[k].row < 5)
                QCOMPARE(gap[k].name(), QString("#000000"));
        // Nothing drawable, nothing drawn.
        scene.marquee = "~~~";
        for (const QColor &c : Effects::render(layout, scene, ThemePalette{}, 0.3))
            QCOMPARE(c.name(), QString("#000000"));
    }

    void offIsDarkAndUnlitKeysStayDark() {
        Scene scene;
        scene.on = false;
        for (const auto &c : Effects::render(Layout::x15(), scene, ThemePalette{}, 0))
            QCOMPARE(c.rgb(), QColor(Qt::black).rgb());

        scene.on = true;
        const auto frame = Effects::render(Layout::x15(), scene, ThemePalette{}, 0);
        QCOMPARE(frame[Layout::x15().indexOf("space")].rgb(), QColor(Qt::black).rgb());
    }

    void finishDimsAndKeepsGreysGrey() {
        Scene scene;
        scene.brightness = 0;
        QCOMPARE(Effects::finish(QColor("#ff8800"), scene).rgb(), QColor(Qt::black).rgb());
        scene.brightness = 100;
        scene.vivid = 100;
        QCOMPARE(Effects::finish(QColor("#808080"), scene).name(), QString("#808080"));
        QVERIFY(Effects::finish(QColor("#a0c0e0"), scene).hsvSaturationF() > QColor("#a0c0e0").hsvSaturationF());
    }

    void paintUsesSlotsAndColours() {
        Scene scene;
        scene.mode = "paint";
        scene.followTheme = false;
        scene.paint = {{"q", "@1"}, {"w", "#123456"}};
        const auto frame = Effects::render(Layout::x15(), scene, ThemePalette{}, 0);
        QCOMPARE(frame[Layout::x15().indexOf("q")], scene.colors[1]);
        QCOMPARE(frame[Layout::x15().indexOf("w")], QColor("#123456"));
        QCOMPARE(frame[Layout::x15().indexOf("e")], scene.colors[3]);
    }

    void spellLightsTheWord() {
        Scene scene;
        scene.pattern = "word";
        scene.word = "Hi";
        scene.followTheme = false;
        const auto frame = Effects::render(Layout::x15(), scene, ThemePalette{}, 0);
        QCOMPARE(frame[Layout::x15().indexOf("h")], scene.colors[1]);
        QCOMPARE(frame[Layout::x15().indexOf("i")], scene.colors[0]);
        QCOMPARE(frame[Layout::x15().indexOf("j")], scene.colors[3]);
    }

    // --- the theme ---

    void paletteFallsBack() {
        QTemporaryDir dir;
        PaletteWatcher watcher(dir.path());
        QCOMPARE(watcher.palette().accent.name(), QString("#ffd60a"));
        QCOMPARE(watcher.palette().slotColors().size(), 4);
        QVERIFY(watcher.palette().cycle().size() >= 3);
    }

    void paletteSlotsComeFromTheTheme() {
        QTemporaryDir dir;
        writeFile(dir.path() + "/theme/colors.toml", themeToml());
        const ThemePalette palette = ThemePalette::read(dir.path() + "/theme/colors.toml");
        const auto slot = palette.slotColors();
        // The keys light the accent's hue, saturated and at full brightness.
        QVERIFY(hueGap(slot[0], QColor("#51b3fc")) < 0.01);
        QVERIFY(slot[0].hsvSaturationF() >= 0.9);
        QCOMPARE(slot[0].valueF(), 1.0);
        // The second slot is a theme hue far round the wheel from the accent,
        // turned up the same way.
        bool fromTheme = false;
        for (const auto &c : palette.named.values())
            fromTheme = fromTheme || (c.hsvSaturationF() > 0.25 && hueGap(c, slot[1]) < 0.01);
        QVERIFY(fromTheme);
        QVERIFY(hueGap(slot[0], slot[1]) > 0.25);
        QCOMPARE(slot[1].valueF(), 1.0);
        QCOMPARE(slot[2].valueF(), 1.0);
        // The background slot is a dim glow, not a lit colour.
        QVERIFY(slot[3].valueF() < 0.2);
        // Every colour the animations sweep through lights at full strength.
        for (const auto &c : palette.cycle())
            QCOMPARE(c.valueF(), 1.0);
    }

    void paletteFollowsATheme() {
        QTemporaryDir dir;
        writeFile(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        PaletteWatcher watcher(dir.path());
        QSignalSpy spy(&watcher, &PaletteWatcher::changed);
        // A theme switch replaces the file.
        QFile::remove(dir.path() + "/theme/colors.toml");
        writeFile(dir.path() + "/theme/colors.toml", themeToml());
        QVERIFY(spy.wait(2000));
        QCOMPARE(watcher.palette().accent.name(), QString("#51b3fc"));
    }

    // A teal picture with a small red spot, in a theme full of other hues:
    // the keys take only the teal and the red.
    void paletteLightsOnlyTheWallpapersColours() {
        QTemporaryDir dir;
        writeFile(dir.path() + "/theme/colors.toml", themeToml());
        QImage picture(400, 300, QImage::Format_RGB32);
        picture.fill(QColor("#101010"));
        for (int y = 40; y < 260; ++y)
            for (int x = 80; x < 320; ++x)
                picture.setPixelColor(x, y, QColor("#4f9a9c"));
        for (int y = 120; y < 132; ++y)
            for (int x = 150; x < 170; ++x)
                picture.setPixelColor(x, y, QColor("#e0283c"));
        // Omarchy keeps the wallpaper as a link named just "background".
        QVERIFY(picture.save(dir.path() + "/background", "PNG"));

        PaletteWatcher watcher(dir.path());
        const auto &palette = watcher.palette();
        QCOMPARE(palette.wallpaper.size(), 2);
        QVERIFY(hueGap(palette.wallpaper[0], QColor("#4f9a9c")) < 0.02);
        QVERIFY(hueGap(palette.wallpaper[1], QColor("#e0283c")) < 0.02);
        auto fromWallpaper = [](const QColor &c) {
            return c.hsvSaturationF() < 0.08 || hueGap(c, QColor("#4f9a9c")) < 0.02 || hueGap(c, QColor("#e0283c")) < 0.02;
        };
        for (const auto &c : palette.slotColors())
            QVERIFY2(fromWallpaper(c), qPrintable(c.name()));
        for (const auto &c : palette.cycle())
            QVERIFY2(fromWallpaper(c), qPrintable(c.name()));
        // The theme's accent (a blue) is nowhere on the keys.
        QVERIFY(hueGap(palette.slotColors()[0], QColor("#51b3fc")) > 0.05);
    }

    // One hue fills the slots with shades of itself; a grey picture lights grey.
    void paletteNeverInventsHues() {
        QTemporaryDir dir;
        QImage picture(200, 100, QImage::Format_RGB32);
        picture.fill(QColor("#c46a1c"));
        QVERIFY(picture.save(dir.path() + "/one.png"));
        const auto one = ThemePalette::read(dir.path() + "/none.toml", dir.path() + "/one.png");
        for (const auto &c : one.slotColors())
            QVERIFY(hueGap(c, QColor("#c46a1c")) < 0.02);
        QVERIFY(one.cycle().size() >= 3);

        picture.fill(QColor("#3a3a3a"));
        QVERIFY(picture.save(dir.path() + "/grey.png"));
        const auto grey = ThemePalette::read(dir.path() + "/none.toml", dir.path() + "/grey.png");
        for (const auto &c : grey.slotColors())
            QVERIFY(c.hsvSaturationF() < 0.08);
    }

    // --- saving ---

    void sceneSurvivesARoundTrip() {
        Scene scene;
        scene.mode = "paint";
        scene.paint = {{"q", "@2"}, {"a", "#abcdef"}};
        scene.speed = 2.5;
        scene.chassis = "keyboard";
        scene.followTheme = false;
        QCOMPARE(Scene::fromJson(scene.toJson()), scene);
    }

    void brokenScenesAreTamed() {
        const auto json = QJsonDocument::fromJson(
            "{\"mode\":\"dance\",\"speed\":99,\"brightness\":-4,"
            "\"paint\":{\"q\":\"red\",\"w\":\"@9\",\"e\":\"#00FF00\"},\"chassis\":\"disco\"}").object();
        const Scene scene = Scene::fromJson(json);
        QCOMPARE(scene.mode, Scene().mode);
        QCOMPARE(scene.speed, 3.0);
        QCOMPARE(scene.brightness, 0);
        QCOMPARE(scene.paint.size(), 1);
        QCOMPARE(scene.paint.value("e"), QString("#00ff00"));
        QCOMPARE(scene.chassis, Scene().chassis);
    }

    void storeSavesAndSeesOutsideChanges() {
        QTemporaryDir dir;
        Store store(dir.path());
        Scene scene;
        scene.pattern = "heart";
        QVERIFY(store.save(scene));
        Store other(dir.path());
        QCOMPARE(other.scene().pattern, QString("heart"));

        QSignalSpy spy(&store, &Store::changed);
        scene.pattern = "invader";
        QVERIFY(other.save(scene));
        QVERIFY(spy.wait(2000));
        QCOMPARE(store.scene().pattern, QString("invader"));
    }

    void statusReadsBack() {
        QTemporaryDir dir;
        DriverStatus status;
        status.pid = QCoreApplication::applicationPid();
        status.keyboard = "hidraw /dev/hidraw3";
        QVERIFY(status.write(dir.path() + "/status.json"));
        const auto read = DriverStatus::read(dir.path() + "/status.json");
        QCOMPARE(read.keyboard, status.keyboard);
        // This test isn't an alienflare process, so it doesn't count as one.
        QVERIFY(!read.running());
    }

    // --- the window's backend ---

    void choosingAPresetTakesItsColours() {
        QTemporaryDir config, themeDir, state;
        Lights lights(config.path(), themeDir.path(), state.path() + "/status.json");
        lights.setFollowTheme(false);
        lights.choosePattern("pacman");
        QCOMPARE(lights.mode(), QString("pattern"));
        QCOMPARE(lights.colors().first(), Effects::findPattern("pacman")->colors.first().name());
        QCOMPARE(lights.slotNames().first(), QString("Pac-Man"));
        lights.step(1);
        QVERIFY(lights.pattern() != "pacman");
    }

    void undoAndRedo() {
        QTemporaryDir config, themeDir, state;
        Lights lights(config.path(), themeDir.path(), state.path() + "/status.json");
        lights.chooseAnimation("fire");
        lights.setBrightness(40);
        QCOMPARE(lights.brightness(), 40);
        lights.undo();
        QCOMPARE(lights.brightness(), 100);
        lights.redo();
        QCOMPARE(lights.brightness(), 40);
        // Every step is on disk for the lighting service.
        QCOMPARE(Store(config.path()).scene().brightness, 40);
    }

    void aStrokeIsOneUndoStep() {
        QTemporaryDir config, themeDir, state;
        Lights lights(config.path(), themeDir.path(), state.path() + "/status.json");
        lights.setMode("paint");
        lights.clearPaint();
        lights.setBrush("#ff0000");
        lights.paintKey("q");
        lights.paintKey("w");
        lights.paintKey("e");
        lights.endStroke();
        QCOMPARE(lights.paintedCount(), 3);
        lights.undo();
        QCOMPARE(lights.paintedCount(), 0);
        // The space bar has no led to paint.
        lights.paintKey("space");
        QCOMPARE(lights.paintedCount(), 0);
    }

    void pickingAColourLeavesTheThemeGently() {
        QTemporaryDir config, themeDir, state;
        writeFile(themeDir.path() + "/theme/colors.toml", themeToml());
        Lights lights(config.path(), themeDir.path(), state.path() + "/status.json");
        lights.setFollowTheme(true);
        const QStringList themed = lights.colors();
        lights.setSlotColor(2, "#00ff00");
        QVERIFY(!lights.followTheme());
        QCOMPARE(lights.colors()[0], themed[0]);
        QCOMPARE(lights.colors()[2], QString("#00ff00"));
    }

    void bakingKeepsThemeSlots() {
        QTemporaryDir config, themeDir, state;
        Lights lights(config.path(), themeDir.path(), state.path() + "/status.json");
        lights.choosePattern("alien");
        lights.bakeToPaint();
        QCOMPARE(lights.mode(), QString("paint"));
        const Scene &scene = lights.scene();
        QCOMPARE(scene.paint.value("e"), QString("@1"));
        QVERIFY(lights.paintedCount() > 60);
    }

};

int runLightsTests(int argc, char **argv)
{
    LightsTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "lights_tests.moc"
