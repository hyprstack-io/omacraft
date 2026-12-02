#pragma once

#include <QObject>
#include <QStringList>

// Opens the OmaDamn Dashboard from the window (About's link): this same
// binary's `omadamn` command in the user's terminal, the way Omarchy opens
// its own TUIs, or brings it forward if it's already open.
namespace Omadamn {

class Launcher : public QObject {
    Q_OBJECT

public:
    // runCommands false only records what open() would run, for tests.
    explicit Launcher(bool runCommands = true, QObject *parent = nullptr) : QObject(parent), m_runCommands(runCommands) {}

    static inline const QString kAppId = "org.omarchy.omadamn";

    // The program and arguments that open it, given this binary's path and
    // which of Omarchy's launchers are installed.
    static QStringList command(const QString &binary, bool omarchyLauncher, bool terminalExec);

    // false when there's no terminal launcher to open it with.
    Q_INVOKABLE bool open();
    QStringList lastCommand() const { return m_lastCommand; }

private:
    bool m_runCommands;
    QStringList m_lastCommand;
};

} // namespace Omadamn
