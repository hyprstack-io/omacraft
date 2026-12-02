#include "opener.h"

#include <QCoreApplication>

#include "../proc.h"

namespace Omadamn {

QStringList Launcher::command(const QString &binary, bool omarchyLauncher, bool terminalExec) {
    // Omarchy's launcher focuses a dashboard that's already open, and gives
    // the window an org.omarchy.* id, so it's styled as a terminal.
    if (omarchyLauncher)
        return {"omarchy-launch-or-focus-tui", "--app-id=" + kAppId, binary, "omadamn"};
    if (terminalExec)
        return {"xdg-terminal-exec", "--app-id=" + kAppId, "-e", binary, "omadamn"};
    return {};
}

bool Launcher::open() {
    const QStringList argv = command(QCoreApplication::applicationFilePath(),
                                     !Proc::which("omarchy-launch-or-focus-tui").isEmpty(),
                                     !Proc::which("xdg-terminal-exec").isEmpty());
    m_lastCommand = argv;
    if (argv.isEmpty())
        return false;
    return !m_runCommands || Proc::detach(argv.first(), argv.mid(1));
}

} // namespace Omadamn
