#include "proc.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <memory>

namespace Proc {

QString Result::message() const {
    QString text = QString::fromUtf8(err).trimmed();
    if (text.isEmpty())
        text = QString::fromUtf8(out).trimmed();
    // Long tracebacks bury the point; the last lines carry it.
    QStringList lines = text.split('\n');
    if (lines.size() > 6)
        lines = lines.mid(lines.size() - 6);
    return lines.join('\n');
}

void run(QObject *context, const QString &program, const QStringList &arguments, Done done, int timeoutMs) {
    auto *process = new QProcess(context);
    auto finished = std::make_shared<bool>(false);

    auto finish = [process, done, finished](int exitCode, const QByteArray &extraErr) {
        if (*finished)
            return;
        *finished = true;
        Result result;
        result.exitCode = exitCode;
        result.out = process->readAllStandardOutput();
        result.err = process->readAllStandardError() + extraErr;
        process->deleteLater();
        if (done)
            done(result);
    };

    QObject::connect(process, &QProcess::finished, process, [process, finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit ? code : -1, {});
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [process, program, finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(-1, QString("%1 couldn't start: %2").arg(program, process->errorString()).toUtf8());
    });

    if (timeoutMs > 0) {
        QPointer<QProcess> guard(process);
        QTimer::singleShot(timeoutMs, process, [guard, program, finish] {
            if (guard && guard->state() != QProcess::NotRunning) {
                guard->kill();
                finish(-1, QString("%1 took too long and was stopped").arg(program).toUtf8());
            }
        });
    }

    // The process goes with its context. Stop it first, and without a
    // callback into a half-destroyed object, rather than let ~QProcess warn
    // that it was destroyed while still running.
    if (context) {
        QPointer<QProcess> owned(process);
        QObject::connect(context, &QObject::destroyed, process, [owned, finished] {
            if (!owned || *finished)
                return;
            *finished = true;
            owned->disconnect();
            owned->kill();
            owned->waitForFinished(1000);
        });
    }

    process->start(program, arguments);
}

bool detach(const QString &program, const QStringList &arguments) {
    return QProcess::startDetached(program, arguments);
}

bool inTerminal(const QString &command) {
    return detach("omarchy-launch-floating-terminal-with-presentation", {command});
}

QString shellQuote(const QString &value) {
    QString quoted = value;
    quoted.replace("'", "'\\''");
    return "'" + quoted + "'";
}

QString expandHome(const QString &path, const QString &home) {
    if (path == "~")
        return home;
    if (path.startsWith("~/"))
        return home + path.mid(1);
    return path;
}

bool writeAtomically(const QString &path, const QByteArray &bytes, QString *error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = QString("Couldn't save %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

bool writeInPlace(const QString &path, const QByteArray &bytes, QString *error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite) || !file.seek(0) || file.write(bytes) != bytes.size()
        || !file.resize(bytes.size()) || !file.flush()) {
        if (error)
            *error = QString("Couldn't save %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

QString which(const QString &program) {
    return QStandardPaths::findExecutable(program);
}

namespace {

// Standalone polkit agents, by process name.
bool otherPolkitAgent() {
    static const QStringList names{"hyprpolkitagent", "polkit-gnome-au", "polkit-kde-auth", "lxpolkit",
                                   "polkit-mate-aut", "mate-polkit", "xfce-polkit", "soteria", "polkit-agent"};
    for (const QFileInfo &proc : QDir("/proc").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        proc.fileName().toInt(&numeric);
        if (!numeric)
            continue;
        QFile comm(proc.filePath() + "/comm");
        if (comm.open(QIODevice::ReadOnly) && names.contains(QString::fromUtf8(comm.readAll()).trimmed()))
            return true;
    }
    return false;
}

void askForAgent(QObject *context, std::shared_ptr<std::function<void(const QString &)>> ready, qint64 deadline) {
    run(context, "omarchy-shell", {"shell", "listPlugins"}, [context, ready, deadline](const Result &result) {
        const QString verdict = polkitVerdict(result.ok() ? result.out : QByteArray(), result.ok(), otherPolkitAgent());
        if (verdict != "wait") {
            (*ready)(verdict);
            return;
        }
        if (QDateTime::currentMSecsSinceEpoch() >= deadline) {
            (*ready)("The Omarchy shell isn't answering, and it runs the polkit agent that asks for your password. "
                     "Once it's back (omarchy restart shell), try again.");
            return;
        }
        QTimer::singleShot(1000, context, [context, ready, deadline] { askForAgent(context, ready, deadline); });
    }, 5000);
}

} // namespace

QString polkitVerdict(const QByteArray &plugins, bool shellAnswered, bool otherAgent) {
    if (otherAgent)
        return {};
    if (!shellAnswered)
        return "wait";
    for (const QJsonValue &plugin : QJsonDocument::fromJson(plugins).array()) {
        const QJsonObject o = plugin.toObject();
        if (o.value("id").toString() == "omarchy.polkit")
            return o.value("enabled").toBool() ? QString()
                : QString("The shell's polkit agent (omarchy.polkit) is turned off, so nothing can ask for your "
                          "password. Turn it back on: omarchy-shell shell setPluginEnabled omarchy.polkit true");
    }
    return "This Omarchy shell has no polkit agent plugin, and no other agent is running to ask for your password.";
}

void whenPolkitAgent(QObject *context, std::function<void(const QString &problem)> ready, int timeoutMs) {
    auto callback = std::make_shared<std::function<void(const QString &)>>(std::move(ready));
    // Not Omarchy's shell: leave it to whatever agent the desktop runs.
    if (which("omarchy-shell").isEmpty()) {
        QTimer::singleShot(0, context, [callback] { (*callback)({}); });
        return;
    }
    askForAgent(context, callback, QDateTime::currentMSecsSinceEpoch() + timeoutMs);
}

} // namespace Proc
