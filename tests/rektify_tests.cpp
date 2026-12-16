// The REKTify page: RektifyHost shows REKTify's own view with REKTify's
// objects in a child context (OmaCraft's `theme` must stay OmaCraft's), stays
// empty without its helper, and REKTify's code is OmaCraft's own.

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>

#include "omacraft_tests.h"
#include "rektifyhost.h"

namespace {

// A stand-in for the rektify package: a helper that does nothing, no checks.
QString fakePackage(QTemporaryDir &dir) {
    QDir().mkpath(dir.path() + "/checks");
    QFile helper(dir.path() + "/rektify-helper");
    if (helper.open(QIODevice::WriteOnly))
        helper.write("#!/bin/sh\nexit 0\n");
    helper.close();
    helper.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return dir.path();
}

// OmaCraft's page, as far as the host cares: a root context with its own theme.
QObject *page(QQmlEngine &engine, QObject *omacraftTheme) {
    qmlRegisterType<RektifyHost>("Omacraft", 1, 0, "RektifyHost");
    engine.rootContext()->setContextProperty("theme", omacraftTheme);
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport Omacraft\n"
                      "Item { width: 1200; height: 800; property alias host: host\n"
                      "  property var themeHere: theme\n"
                      "  RektifyHost { id: host; objectName: 'host'; anchors.fill: parent } }",
                      QUrl());
    QObject *object = component.create();
    if (!object)
        qWarning() << component.errorString();
    return object;
}

}  // namespace

void OmacraftTests::rektifyHostGivesTheViewItsOwnContext() {
    // REKTify keeps its state and settings under these; keep them off the real ones.
    QTemporaryDir home, package;
    const QByteArray oldConfig = qgetenv("XDG_CONFIG_HOME"), oldState = qgetenv("XDG_STATE_HOME");
    qputenv("XDG_CONFIG_HOME", (home.path() + "/.config").toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + "/.local/state").toUtf8());
    const auto restore = qScopeGuard([&] {
        oldConfig.isNull() ? qunsetenv("XDG_CONFIG_HOME") : qputenv("XDG_CONFIG_HOME", oldConfig);
        oldState.isNull() ? qunsetenv("XDG_STATE_HOME") : qputenv("XDG_STATE_HOME", oldState);
        RektifyHost::setLibDirForTests({});
    });
    RektifyHost::setLibDirForTests(fakePackage(package));

    QQmlEngine engine;
    QObject omacraftTheme;
    omacraftTheme.setObjectName("omacraft-theme");
    std::unique_ptr<QObject> root(page(engine, &omacraftTheme));
    QVERIFY(root);
    auto *host = root->findChild<RektifyHost *>("host");
    QVERIFY(host);
    QVERIFY(host->installed());
    // Nothing is made until the page opens.
    QVERIFY(!host->view());

    host->setActive(true);
    QVERIFY2(host->view(), qPrintable(host->error()));
    QCOMPARE(host->view()->property("embedded").toBool(), true);
    QCOMPARE(host->view()->property("active").toBool(), true);
    QCOMPARE(host->view()->size(), QSizeF(1200, 800));

    // REKTify's names in its context; OmaCraft's theme untouched outside it.
    auto *context = host->viewContext();
    QVERIFY(context);
    for (const char *name : {"theme", "backend", "hub", "network", "scanner", "isolation", "report"})
        QVERIFY2(context->contextProperty(name).value<QObject *>(), name);
    QVERIFY(context->contextProperty("theme").value<QObject *>() != &omacraftTheme);
    QCOMPARE(engine.rootContext()->contextProperty("theme").value<QObject *>(), &omacraftTheme);
    QCOMPARE(root->property("themeHere").value<QObject *>(), &omacraftTheme);

    // Leaving the page hands the keys back.
    host->setActive(false);
    QCOMPARE(host->view()->property("active").toBool(), false);
}

void OmacraftTests::rektifyHostStaysEmptyWithoutThePackage() {
    QTemporaryDir empty;
    RektifyHost::setLibDirForTests(empty.path());
    QQmlEngine engine;
    QObject omacraftTheme;
    std::unique_ptr<QObject> root(page(engine, &omacraftTheme));
    auto *host = root->findChild<RektifyHost *>("host");
    QVERIFY(host);
    QVERIFY(!host->installed());
    QVERIFY(host->missing().contains("rektify-helper"));
    host->setActive(true);
    QVERIFY(!host->view());
    QVERIFY(host->error().isEmpty());
    RektifyHost::setLibDirForTests({});
}

void OmacraftTests::rektifyLivesInOmacraft() {
    // REKTify is OmaCraft's own code now: its helper is installed under
    // OmaCraft's lib folder, and nothing names the old rektify package.
    QCOMPARE(QString(RektifyHost::kLibDir), QString("/usr/lib/omacraft/rektify"));
    const QString root = QStringLiteral(OMACRAFT_SOURCE_DIR);
    QVERIFY(QFileInfo(root + "/packaging/helpers/rektify/rektify-helper").isExecutable());
    QVERIFY(QDir(root + "/packaging/helpers/rektify/checks").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() >= 60);
    QVERIFY(QFile::exists(root + "/packaging/helpers/rektify/scanner/server.cjs"));
    QVERIFY(QFileInfo(root + "/bin/omacraft-wazuh").isExecutable());
    QVERIFY(!QFile::exists(root + "/bin/sync-rektify"));
    // A build run from a checkout uses the checkout's helper; an installed
    // OmaCraft (under /usr) never looks outside /usr/lib/omacraft.
    QCOMPARE(RektifyHost::checkoutLibDir(root + "/build"), QDir::cleanPath(root + "/packaging/helpers/rektify"));
    QVERIFY(RektifyHost::checkoutLibDir("/usr/bin").isEmpty());
    QVERIFY(RektifyHost::checkoutLibDir(QDir::tempPath() + "/no-such-checkout/build").isEmpty());
    for (const auto &info : QDir(root + "/src/rektify").entryInfoList(QDir::Files)) {
        QFile f(info.filePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        for (const char *stale : {"/usr/lib/rektify", "/usr/share/rektify", "Copied from REKTify", "bin/sync-rektify",
                                  "rektify-wazuh"})
            QVERIFY2(!text.contains(stale), qPrintable(info.fileName() + " still says " + stale));
    }
}
