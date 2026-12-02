// HyprSettings: omaset's file formats, byte for byte, and the page's edits.
// Everything runs in a temp home with commands off, so Hyprland is never
// asked or touched.

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "hyprsettings.h"

namespace {

void put(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

QByteArray slurp(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

const QByteArray kHyprland = "-- Omarchy's hyprland.lua\n"
                             "require(\"default.hypr.base\")\n"
                             "\n"
                             "-- Toggles\n"
                             "require(\"default.hypr.toggles\")\n";

} // namespace

class HyprSettingsTests : public QObject {
    Q_OBJECT

private slots:
    void writesLuaValuesAsOmasetDoes() {
        QCOMPARE(HyprSettings::luaValue(true), QString("true"));
        QCOMPARE(HyprSettings::luaValue(7), QString("7"));
        QCOMPARE(HyprSettings::luaValue(1.0), QString("1"));
        QCOMPARE(HyprSettings::luaValue(0.85), QString("0.85"));
        QCOMPARE(HyprSettings::luaValue(0.0125), QString("0.013"));
        QCOMPARE(HyprSettings::luaValue(QString("a \"b\"\\\nc")), QString("\"a \\\"b\\\"\\\\\\nc\""));
    }

    void nestsDottedKeysIntoTables() {
        const QString lua = HyprSettings::omasetLua({{"decoration.blur.size", 8},
                                                     {"decoration.rounding", 4},
                                                     {"general.gaps_in", 5}});
        QCOMPARE(lua, QString("-- Written by Omarchy Settings (omaset) and rewritten whenever a setting\n"
                              "-- changes there. Reset a setting in the app to hand it back to Omarchy.\n"
                              "\nhl.config({\n"
                              "  decoration = {\n"
                              "    blur = {\n"
                              "      size = 8,\n"
                              "    },\n"
                              "    rounding = 4,\n"
                              "  },\n"
                              "  general = {\n"
                              "    gaps_in = 5,\n"
                              "  },\n"
                              "})\n"));
        // Nothing set: just the header, no empty call.
        QVERIFY(!HyprSettings::omasetLua({}).contains("hl.config"));
        // A key Lua can't take bare is quoted.
        QVERIFY(HyprSettings::luaTable({{"2x", 1}}).contains("[\"2x\"] = 1"));
    }

    void addsTheRequireBeforeOmarchysToggles() {
        const QString once = HyprSettings::withOmasetRequire(QString::fromUtf8(kHyprland));
        const int require = once.indexOf("require(\"hypr.omaset\")");
        QVERIFY(require > 0);
        // Above the toggles and their comment, so a toggle still wins.
        QVERIFY(require < once.indexOf("-- Toggles"));
        // Only ever once.
        QCOMPARE(HyprSettings::withOmasetRequire(once), once);
        // No toggles: at the end.
        const QString plain = HyprSettings::withOmasetRequire("require(\"x\")");
        QVERIFY(plain.endsWith("require(\"hypr.omaset\")\n"));
    }

    void readsHyprctlAnswers() {
        QCOMPARE(HyprSettings::parseOption(R"({"option":"general:border_size","int":2})"), QVariant(2));
        QCOMPARE(HyprSettings::parseOption(R"({"float":0.85})"), QVariant(0.85));
        QCOMPARE(HyprSettings::parseOption(R"({"css":"5 10 5 10"})"), QVariant(5));
        QCOMPARE(HyprSettings::parseOption(R"({"bool":true})"), QVariant(true));
        QCOMPARE(HyprSettings::parseOption(R"({"gradient":"ee1a1a1a 45deg"})"), QVariant("rgba(1a1a1aee)"));
        QCOMPARE(HyprSettings::parseOption(R"({"color":"0xFF00AA11"})"), QVariant("rgba(00aa11ff)"));
        QCOMPARE(HyprSettings::parseOption(R"({"str":"[[EMPTY]]"})"), QVariant(QString()));
        QVERIFY(!HyprSettings::parseOption("not json").isValid());
    }

    void savesASettingWhereOmasetKeepsIt() {
        QTemporaryDir home;
        put(home.path() + "/.config/hypr/hyprland.lua", kHyprland);
        put(home.path() + "/.config/hypr/omaset.json", R"({"general.gaps_in": 3})");
        HyprSettings settings(home.path(), false);
        QCOMPARE(settings.values().value("general.gaps_in").toInt(), 3);

        // Out of range is clamped to the option's own limits.
        settings.setValue("general.border_size", 99);
        QVERIFY(settings.error().isEmpty());
        const QJsonObject saved = QJsonDocument::fromJson(slurp(settings.omasetJsonPath())).object();
        QCOMPARE(saved.value("general.border_size").toInt(), 10);
        // omaset's own value is kept.
        QCOMPARE(saved.value("general.gaps_in").toInt(), 3);
        const QByteArray lua = slurp(settings.omasetLuaPath());
        QVERIFY(lua.contains("border_size = 10,"));
        QVERIFY(lua.contains("gaps_in = 3,"));
        // hyprland.lua now loads it, and the old one was kept beside it.
        QVERIFY(slurp(home.path() + "/.config/hypr/hyprland.lua").contains("require(\"hypr.omaset\")"));
        QCOMPARE(QDir(home.path() + "/.config/hypr").entryList({"hyprland.lua.bak.*"}).size(), 1);

        // Unknown keys and malformed colours change nothing.
        settings.setValue("misc.anything", 1);
        QVERIFY(!QJsonDocument::fromJson(slurp(settings.omasetJsonPath())).object().contains("misc.anything"));
        settings.setValue("decoration.shadow.color", "red");
        QVERIFY(!settings.error().isEmpty());
        settings.dismissError();
        settings.setValue("decoration.shadow.color", "rgba(1A1A1AEE)");
        QCOMPARE(settings.values().value("decoration.shadow.color").toString(), QString("rgba(1a1a1aee)"));

        // Reset hands the option back.
        settings.reset("general.border_size");
        QVERIFY(!QJsonDocument::fromJson(slurp(settings.omasetJsonPath())).object().contains("general.border_size"));
        QVERIFY(!slurp(settings.omasetLuaPath()).contains("border_size"));
    }

    void saysWhenSettingsWontSurviveARestart() {
        QTemporaryDir home;
        HyprSettings settings(home.path(), false);
        settings.setValue("decoration.rounding", 6);
        QVERIFY(settings.error().contains("won't survive a restart"));
    }

    void reportsWhatModarchyOverrides() {
        QTemporaryDir home;
        put(home.path() + "/.config/modarchy/hyprland.json",
            R"({"saved": {"decoration.rounding": 12, "not.an.option": 1}})");
        put(home.path() + "/.config/hypr/hyprland.lua", kHyprland);
        // Not loaded by hyprland.lua: it doesn't win, so nothing is reported.
        QVERIFY(HyprSettings(home.path(), false).modarchy().isEmpty());
        put(home.path() + "/.config/hypr/hyprland.lua", kHyprland + "require(\"hypr.modarchy\")\n");
        const QVariantMap modarchy = HyprSettings(home.path(), false).modarchy();
        QCOMPARE(modarchy.keys(), QStringList{"decoration.rounding"});
        QCOMPARE(modarchy.value("decoration.rounding").toInt(), 12);
    }

    void keepsOneOpacityRulePerApp() {
        QTemporaryDir home;
        put(home.path() + "/.config/hypr/hyprland.lua", kHyprland);
        HyprSettings settings(home.path(), false);
        settings.addOpacityRule("  ", 0.9, 0.8);
        QVERIFY(!settings.error().isEmpty());
        settings.addOpacityRule("kitty", 0.9, 0.8);
        settings.addOpacityRule("firefox", 2.0, 0.0);
        settings.addOpacityRule("kitty", 0.95, 0.7);
        QCOMPARE(settings.opacityRules().size(), 2);
        const QVariantMap firefox = settings.opacityRules().first().toMap();
        QCOMPARE(firefox.value("active").toDouble(), 1.0);
        QCOMPARE(firefox.value("inactive").toDouble(), 0.1);
        const QByteArray lua = slurp(settings.rulesLuaPath());
        QVERIFY(lua.contains("o.window(\"kitty\", { opacity = \"0.95 0.7\" })"));
        QVERIFY(!lua.contains("0.9 0.8"));
        QVERIFY(slurp(home.path() + "/.config/hypr/hyprland.lua").contains("pcall(require, \"hypr.omacraft_opacity\")"));
        // It reads back the same.
        QCOMPARE(HyprSettings(home.path(), false).opacityRules(), settings.opacityRules());
        settings.removeOpacityRule(5);
        settings.removeOpacityRule(0);
        QCOMPARE(settings.opacityRules().size(), 1);
        QVERIFY(!slurp(settings.rulesLuaPath()).contains("firefox"));
    }
};

int runHyprSettingsTests(int argc, char **argv)
{
    HyprSettingsTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "hyprsettings_tests.moc"
