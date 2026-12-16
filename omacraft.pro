QT += core gui qml quick quickcontrols2 dbus network webenginequick webenginecore

CONFIG += c++20 release
TARGET = omacraft
TEMPLATE = app

# One version, shared with the package. It goes into a generated header, not
# a -D flag: make doesn't recompile when a flag changes, so a bumped VERSION
# kept the old number in the binary. The header is rewritten only when the
# version changes, and main.cpp includes it, so a bump rebuilds main.o.
VERSION = $$cat($$PWD/VERSION)
VERSION_HEADER = $$OUT_PWD/version.h
VERSION_LINE = "$${LITERAL_HASH}define OMACRAFT_VERSION \"$$VERSION\""
!equals(VERSION_LINE, $$cat($$VERSION_HEADER, lines)) {
    write_file($$VERSION_HEADER, VERSION_LINE)|error("Couldn't write $$VERSION_HEADER")
}
INCLUDEPATH += $$OUT_PWD

HEADERS += \
    src/omadamn/screen.h src/omadamn/scan.h src/omadamn/view.h src/omadamn/dashboard.h src/omadamn/opener.h \
    src/activity.h \
    src/agentdock.h \
    src/animations.h \
    src/introreel.h \
    src/asciiview.h \
    src/bar.h \
    src/bootsplash.h \
    src/buildconfig.h \
    src/drives.h \
    src/edgetab.h \
    src/folders.h \
    src/filepicker.h \
    src/hardware.h \
    src/hyprcraft.h \
    src/hyprvyzr.h \
    src/rektifyhost.h \
    src/isobuilder.h \
    src/launcher.h \
    src/locklogon.h \
    src/cursoricons.h \
    src/gnomelook.h \
    src/marketplace.h \
    src/burn.h \
    src/omascii.h \
    src/plugins.h \
    src/barmigration.h \
    src/portalfilepicker.h \
    src/proc.h \
    src/replica.h \
    src/rofioma.h \
    src/syntaxhighlighter.h \
    src/theme.h \
    src/themesync.h \
    src/wallpaper.h \
    src/wallpicker.h \
    src/effects.h \
    src/layout.h \
    src/lights.h \
    src/driver.h \
    src/device.h \
    src/chassis.h \
    src/palette.h \
    src/scene.h \
    src/screensaver.h \
    src/store.h

SOURCES += \
    src/omadamn/screen.cpp src/omadamn/scan.cpp src/omadamn/view.cpp src/omadamn/dashboard.cpp src/omadamn/opener.cpp \
    src/main.cpp \
    src/agentdock.cpp \
    src/edgetab.cpp \
    src/animations.cpp \
    src/introreel.cpp \
    src/asciiview.cpp \
    src/bar.cpp \
    src/bootsplash.cpp \
    src/buildconfig.cpp \
    src/drives.cpp \
    src/folders.cpp \
    src/hardware.cpp \
    src/hyprcraft.cpp \
    src/hyprvyzr.cpp \
    src/rektifyhost.cpp \
    src/isobuilder.cpp \
    src/launcher.cpp \
    src/locklogon.cpp \
    src/cursoricons.cpp \
    src/gnomelook.cpp \
    src/marketplace.cpp \
    src/burn.cpp \
    src/omascii.cpp \
    src/plugins.cpp \
    src/barmigration.cpp \
    src/portalfilepicker.cpp \
    src/proc.cpp \
    src/replica.cpp \
    src/rofioma.cpp \
    src/syntaxhighlighter.cpp \
    src/theme.cpp \
    src/themesync.cpp \
    src/wallpaper.cpp \
    src/wallpicker.cpp \
    src/effects.cpp \
    src/layout.cpp \
    src/lights.cpp \
    src/driver.cpp \
    src/device.cpp \
    src/chassis.cpp \
    src/palette.cpp \
    src/scene.cpp \
    src/screensaver.cpp \
    src/store.cpp

# The tab OmaCraft folds into sits on the screen edge as a layer surface.
LIBS += -lLayerShellQtInterface

RESOURCES += src/resources.qrc

# REKTify, OmaCraft's security suite, for the REKTify page.
include(src/rektify/rektify.pri)
