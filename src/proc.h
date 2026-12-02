#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

// Small helpers every page shares: running the plugins' command-line tools
// without blocking the window, and saving files the way Omarchy's own tools do.
namespace Proc {

struct Result {
    int exitCode = -1;
    QByteArray out;
    QByteArray err;
    bool ok() const { return exitCode == 0; }
    // The tool's own words when it fails, so the window can show them.
    QString message() const;
};

using Done = std::function<void(const Result &)>;

// Runs program with arguments and calls done on the main thread. The process
// belongs to context, so it stops with it. A program that can't start reports
// exit code -1 and says so in err.
void run(QObject *context, const QString &program, const QStringList &arguments, Done done = {},
         int timeoutMs = 60000);

// Starts program and leaves it running on its own, for terminals and windows.
bool detach(const QString &program, const QStringList &arguments);

// Runs a shell command in Omarchy's floating terminal, for anything that asks
// for a password or takes long enough to watch.
bool inTerminal(const QString &command);

// Quotes one argument for /bin/sh.
QString shellQuote(const QString &value);

// "~/x" to "/home/me/x"; anything else unchanged.
QString expandHome(const QString &path, const QString &home);

// Writes beside the target, then renames over it, so a crash never leaves a
// half-written file. Creates the parent folder.
bool writeAtomically(const QString &path, const QByteArray &bytes, QString *error = nullptr);

// For a file a shell plugin watches: a rename would leave its watcher on the
// old file, so this writes into the same file instead. It writes over the old
// contents and only then cuts off what's left, so the file is never empty
// mid-write, and it says when any step fails. Creates the parent folder.
bool writeInPlace(const QString &path, const QByteArray &bytes, QString *error = nullptr);

// Where a program is on PATH, or empty.
QString which(const QString &program);

// Whether pkexec has a polkit agent to ask for the password. On Omarchy 4
// the agent is the shell's omarchy.polkit plugin, so it is missing while the
// shell restarts: this asks the shell, retrying for up to timeoutMs, and
// accepts a standalone agent too. ready gets "" when pkexec can go ahead, or
// a sentence saying why not.
void whenPolkitAgent(QObject *context, std::function<void(const QString &problem)> ready, int timeoutMs = 10000);

// The verdict for one answer from `omarchy-shell shell listPlugins` (empty
// when the shell didn't answer), given whether another agent is running.
// "" is ready, "wait" means ask again, anything else is the problem.
QString polkitVerdict(const QByteArray &plugins, bool shellAnswered, bool otherAgent);

} // namespace Proc
