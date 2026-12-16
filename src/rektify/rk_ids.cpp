#include "rk_ids.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#include "rk_backend.h"

namespace {

const char *kWatchUnit = "omacraft-rektify-watch.service";
const char *kIdsUnit = "omacraft-ids.service";
const char *kIdsEnv = "/etc/omacraft/ids.env";
const char *kRules = "/var/lib/suricata/rules/suricata.rules";

// systemctl answers in well under a second; a hung bus mustn't hang the page.
QString systemctl(const QStringList &args) {
    if (QStandardPaths::findExecutable("systemctl").isEmpty())
        return {};
    QProcess p;
    p.start("systemctl", args);
    if (!p.waitForFinished(1500)) {
        p.kill();
        p.waitForFinished(200);
        return {};
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

}  // namespace

Ids::Ids(Backend *backend, const QString &libDir, const IdsEngine::Paths &paths, QObject *parent)
    : QObject(parent), m_backend(backend), m_libDir(libDir), m_paths(paths) {
    m_installPoll.setInterval(3000);
    connect(&m_installPoll, &QTimer::timeout, this, [this] {
        // The terminal runs on its own; notice when the package lands.
        const bool was = m_suricata;
        refresh();
        if ((m_suricata && !was) || ++m_installTicks > 300) {
            m_installPoll.stop();
            if (m_suricata)
                setMessage("Suricata is installed. Pick the network to watch and turn it on.");
            emit changed();
        }
    });
    m_reload.setSingleShot(true);
    m_reload.setInterval(250);
    connect(&m_reload, &QTimer::timeout, this, &Ids::loadAlerts);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reload.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reload.start(); });
    if (m_backend)
        connect(m_backend, &Backend::operationFinished, this, [this](const QString &kind, bool ok) {
            if (!kind.startsWith("task-ids") && kind != "task-undo")
                return;
            refresh();
            if (ok && kind == "task-ids-enable")
                setMessage("Suricata is watching " + m_iface + ". Its alerts reach you through the network watch.");
        });
    refresh();
    loadAlerts();
}

QString Ids::installCommand(const QString &aurHelper) {
    return aurHelper.isEmpty() ? QString() : aurHelper + " -S --needed suricata";
}

QString Ids::suricataState() const {
    if (!m_suricata)
        return "Suricata is not installed";
    if (!m_helperReady)
        return "Suricata is installed, but REKTify's helper isn't (install OmaCraft)";
    if (m_serviceActive)
        return "Suricata is watching " + (m_iface.isEmpty() ? QString("the network") : m_iface);
    if (m_serviceEnabled)
        return "Suricata is switched on but not running";
    return "Suricata is installed and off";
}

void Ids::refresh() {
    m_suricata = !QStandardPaths::findExecutable("suricata").isEmpty();
    m_suricataUpdate = !QStandardPaths::findExecutable("suricata-update").isEmpty();
    m_aurHelper.clear();
    for (const char *helper : {"yay", "paru"})
        if (!QStandardPaths::findExecutable(helper).isEmpty()) {
            m_aurHelper = helper;
            break;
        }
    m_helperReady = QFileInfo(m_libDir + "/rektify-helper").isExecutable() && QFileInfo::exists(m_libDir + "/ids/suricata.yaml");
    m_serviceActive = systemctl({"is-active", kIdsUnit}) == "active";
    m_serviceEnabled = systemctl({"is-enabled", kIdsUnit}) == "enabled";
    m_watchActive = systemctl({"--user", "is-active", kWatchUnit}) == "active";
    if (!m_watchActive) {
        // A watcher started by hand (no unit installed) counts too.
        QFile state(m_paths.state);
        if (state.open(QIODevice::ReadOnly)) {
            const auto o = QJsonDocument::fromJson(state.readAll()).object();
            const qint64 pid = o.value("pid").toInteger();
            QFile comm(QString("/proc/%1/comm").arg(pid));
            m_watchActive = pid > 0 && pid != QCoreApplication::applicationPid() && comm.open(QIODevice::ReadOnly) && comm.readAll().trimmed() == "omacraft"
                            && QDateTime::fromString(o.value("lastTick").toString(), Qt::ISODate)
                                       .secsTo(QDateTime::currentDateTimeUtc()) < 30;
        }
    }
    m_iface.clear();
    QFile env(kIdsEnv);
    if (env.open(QIODevice::ReadOnly))
        for (const auto &line : QString::fromUtf8(env.readAll()).split('\n'))
            if (line.startsWith("IDS_IFACE="))
                m_iface = line.mid(10).trimmed();
    m_interfaces.clear();
    for (const auto &name : QDir(m_paths.sysNet).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System))
        if (name != "lo" && !name.startsWith("veth") && !name.startsWith("docker") && !name.startsWith("br-")
            && !name.startsWith("virbr"))
            m_interfaces << name;
    m_defaultIface.clear();
    QFile route(m_paths.route);
    if (route.open(QIODevice::ReadOnly)) {
        const QStringList lines = QString::fromUtf8(route.readAll()).split('\n');
        for (const auto &line : lines.mid(1)) {
            const QStringList f = line.simplified().split(' ');
            if (f.size() > 2 && f[1] == "00000000") {
                m_defaultIface = f[0];
                break;
            }
        }
    }
    const QFileInfo rules(kRules);
    m_rulesAt = rules.exists() ? rules.lastModified().toString("d MMM yyyy, HH:mm") : QString();
    m_ruleCount = 0;
    if (rules.size() > 0 && rules.isReadable()) {
        QFile f(kRules);
        if (f.open(QIODevice::ReadOnly))
            while (!f.atEnd())
                if (f.readLine().startsWith("alert"))
                    ++m_ruleCount;
    }
    m_settings = IdsEngine::readSettings(m_paths.settings);
    emit settingsChanged();
    emit changed();
}

void Ids::loadAlerts() {
    const QString dir = QFileInfo(m_paths.alertLog).absolutePath();
    if (QDir(dir).exists() && !m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFile::exists(m_paths.alertLog) && !m_watcher.files().contains(m_paths.alertLog))
        m_watcher.addPath(m_paths.alertLog);
    m_alerts.clear();
    QVariantMap counts{{"critical", 0}, {"high", 0}, {"medium", 0}, {"low", 0}, {"day", 0}};
    const QDateTime dayAgo = QDateTime::currentDateTimeUtc().addDays(-1);
    for (const auto &a : IdsEngine::readAlertLog(m_paths.alertLog, 300)) {
        QVariantMap m = a.toMap();
        m.insert("when", a.time.toLocalTime().toString("d MMM HH:mm:ss"));
        m_alerts << m;
        if (a.time >= dayAgo) {
            counts[a.severity] = counts.value(a.severity).toInt() + 1;
            counts["day"] = counts.value("day").toInt() + 1;
        }
    }
    m_counts = counts;
    emit alertsChanged();
}

void Ids::setMessage(const QString &text) {
    m_message = text;
    emit changed();
}

void Ids::setMonitoring(bool on) {
    if (on) {
        if (QProcess::execute("systemctl", {"--user", "enable", "--now", kWatchUnit}) != 0) {
            // No installed unit (a build run from a checkout): this session only.
            if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {"rektify-watch"})) {
                setMessage(QString("The network watch didn't start: install OmaCraft so %1 is there.").arg(kWatchUnit));
                return;
            }
            setMessage("The network watch is running for this session (its service isn't installed).");
        } else {
            setMessage({});
        }
    } else {
        QProcess::execute("systemctl", {"--user", "disable", "--now", kWatchUnit});
        QFile state(m_paths.state);
        if (state.open(QIODevice::ReadOnly)) {
            const qint64 pid = QJsonDocument::fromJson(state.readAll()).object().value("pid").toInteger();
            QFile comm(QString("/proc/%1/comm").arg(pid));
            // Never this window: it is an "omacraft" process too.
            if (pid > 0 && pid != QCoreApplication::applicationPid() && comm.open(QIODevice::ReadOnly)
                && comm.readAll().trimmed() == "omacraft")
                QProcess::execute("kill", {QString::number(pid)});
        }
        setMessage({});
    }
    QTimer::singleShot(600, this, &Ids::refresh);
}

void Ids::enableSuricata(const QString &iface) {
    if (!m_backend || !m_interfaces.contains(iface))
        return;
    m_backend->systemTask("ids-enable", iface);
    // Suricata's alerts only reach you through the watch.
    if (!m_watchActive)
        setMonitoring(true);
}

void Ids::disableSuricata() {
    if (m_backend)
        m_backend->systemTask("ids-disable", {});
}

void Ids::updateRules() {
    if (m_backend)
        m_backend->systemTask("ids-update-rules", {});
}

void Ids::undoSuricata() {
    if (m_backend)
        m_backend->systemTask("undo", "ids");
}

void Ids::installSuricata() {
    if (m_aurHelper.isEmpty()) {
        setMessage("Suricata is in the AUR. Install yay or paru, or build it with makepkg from "
                   "https://aur.archlinux.org/packages/suricata, then come back here.");
        return;
    }
    // A terminal, not a hidden process: the AUR helper shows the PKGBUILD
    // and asks before building, and that choice is the user's.
    const QStringList args{"--", m_aurHelper, "-S", "--needed", "suricata"};
    if (!QProcess::startDetached("xdg-terminal-exec", args)) {
        setMessage("Couldn't open a terminal. Run this yourself: " + installCommand(m_aurHelper));
        return;
    }
    m_installTicks = 0;
    m_installPoll.start();
    setMessage("Installing Suricata in a terminal. Review the PKGBUILD there; this page notices when it's done.");
}

void Ids::testAlert() {
    IdsEngine::Alert a;
    a.time = QDateTime::currentDateTimeUtc();
    a.severity = "critical";
    a.engine = "sentinel";
    a.title = "Test alert: this is how an attack would look";
    a.detail = "Sent from REKTify → Network → IDS. Nothing is wrong.";
    a.key = "test:" + QString::number(a.time.toSecsSinceEpoch());
    IdsEngine::appendAlerts(m_paths.alertLog, {a});
    IdsEngine::notifyDesktop(a);
    loadAlerts();
}

void Ids::setSetting(const QString &key, const QVariant &value) {
    QVariantMap s = IdsEngine::readSettings(m_paths.settings);
    if (!s.contains(key))
        return;
    if (key == "notifyLevel" && IdsEngine::severityRank(value.toString()) == 0)
        return;
    s.insert(key, key == "notifyLevel" ? QVariant(value.toString()) : QVariant(value.toBool()));
    IdsEngine::writeSettings(m_paths.settings, s);
    m_settings = s;
    emit settingsChanged();
}

void Ids::clearAlerts() {
    // Kept, not deleted: the old log moves aside.
    if (QFile::exists(m_paths.alertLog)) {
        const QString old = m_paths.alertLog + ".old";
        QFile::remove(old);
        QFile::rename(m_paths.alertLog, old);
    }
    loadAlerts();
}
