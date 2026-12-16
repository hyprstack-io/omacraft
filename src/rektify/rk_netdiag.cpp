#include "rk_netdiag.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "rk_idsengine.h"

namespace {

struct StepDef {
    const char *id, *label;
};
const StepDef kSteps[] = {
    {"link", "Connected"},       {"gateway", "Router answers"}, {"internet", "Internet answers"},
    {"dns", "Names resolve"},    {"portal", "No captive portal"}, {"mtu", "Packet size (MTU)"},
};

}  // namespace

NetDiag::NetDiag(QObject *parent) : QObject(parent) {
    connect(&m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (m_index < 0)
            return;
        const QString out = QString::fromUtf8(m_proc.readAllStandardOutput()) + QString::fromUtf8(m_proc.readAllStandardError());
        const QString id = m_steps[m_index].toMap().value("id").toString();
        if (id == "link") {
            QStringList up;
            for (const auto &v : QJsonDocument::fromJson(out.toUtf8()).array()) {
                const QJsonObject o = v.toObject();
                const QString name = o.value("ifname").toString();
                if (name == "lo" || o.value("operstate").toString() != "UP")
                    continue;
                for (const auto &a : o.value("addr_info").toArray())
                    if (a.toObject().value("family").toString() == "inet" && a.toObject().value("scope").toString() == "global") {
                        up << name + " " + a.toObject().value("local").toString();
                        break;
                    }
            }
            if (up.isEmpty())
                finishStep("fail", "No network card is up with an address. Connect to Wi-Fi or plug in a cable.");
            else
                finishStep("ok", up.join(", "));
        } else if (id == "gateway" || id == "internet") {
            const QVariantMap p = parsePing(out);
            const int received = p.value("received").toInt();
            const double loss = p.value("loss").toDouble();
            if (p.isEmpty() || received == 0)
                finishStep("fail", id == "gateway" ? "The router " + m_gateway + " doesn't answer. Check the Wi-Fi signal or cable, or restart the router."
                                                   : "Nothing on the internet answers, though the router does. The router's own connection is down, or a firewall blocks ping.");
            else
                finishStep(loss > 0 ? "warn" : "ok",
                           QString("%1 ms average%2").arg(p.value("avgMs").toDouble(), 0, 'f', 1)
                               .arg(loss > 0 ? QString(", %1% lost: an unsteady link").arg(loss) : QString()));
        } else if (id == "dns") {
            if (code == 0 && !out.trimmed().isEmpty())
                finishStep("ok", "archlinux.org → " + out.section('\n', 0, 0).section(' ', 0, 0));
            else
                finishStep("fail", "Names don't resolve, though the internet answers: your DNS server is down or blocked. "
                                   "Try another in Rule builder → DNS.");
        } else if (id == "portal") {
            if (code == 0 && out.trimmed() == "NetworkManager is online")
                finishStep("ok", "The internet answers as itself.");
            else if (code == 0)
                finishStep("warn", "Something else answered: a captive portal. Open any http:// page in a browser to log in.");
            else
                finishStep("fail", QString("The check page didn't load (curl exit %1).").arg(code));
        } else if (id == "mtu") {
            const int pmtu = parseTracepathPmtu(out);
            if (pmtu < 0)
                finishStep("warn", "tracepath couldn't tell.");
            else
                finishStep(pmtu < 1400 ? "warn" : "ok",
                           QString("%1 bytes%2").arg(pmtu).arg(pmtu < 1400 ? ": small, so some sites may hang half-loaded (a VPN or PPPoE link)" : ""));
        }
    });
    connect(&m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_index >= 0)
            finishStep("skip", m_proc.program() + " isn't installed.");
    });
}

NetDiag::~NetDiag() {
    m_proc.disconnect(this);
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();
        m_proc.waitForFinished(500);
    }
}

QVariantMap NetDiag::parsePing(const QString &text) {
    static const QRegularExpression summary(R"((\d+) packets transmitted, (\d+) received.*?([\d.]+)% packet loss)");
    static const QRegularExpression rtt(R"(= [\d.]+/([\d.]+)/)");
    const auto m = summary.match(text);
    if (!m.hasMatch())
        return {};
    QVariantMap out{{"sent", m.captured(1).toInt()}, {"received", m.captured(2).toInt()}, {"loss", m.captured(3).toDouble()}};
    if (const auto r = rtt.match(text); r.hasMatch() && m.captured(2).toInt() > 0)
        out.insert("avgMs", r.captured(1).toDouble());
    return out;
}

int NetDiag::parseTracepathPmtu(const QString &text) {
    static const QRegularExpression resume(R"(Resume: pmtu (\d+))");
    static const QRegularExpression any(R"(pmtu (\d+))");
    if (const auto m = resume.match(text); m.hasMatch())
        return m.captured(1).toInt();
    int last = -1;
    for (auto it = any.globalMatch(text); it.hasNext();)
        last = it.next().captured(1).toInt();
    return last;
}

void NetDiag::run() {
    if (running())
        return;
    m_steps.clear();
    for (const auto &s : kSteps)
        m_steps << QVariantMap{{"id", s.id}, {"label", s.label}, {"status", "pending"}, {"detail", QString()}};
    m_verdict.clear();
    m_index = -1;
    QFile route("/proc/net/route");
    m_gateway = route.open(QIODevice::ReadOnly) ? IdsEngine::defaultGateway(QString::fromUtf8(route.readAll())) : QString();
    next();
}

void NetDiag::cancel() {
    if (!running())
        return;
    m_index = -1;
    m_proc.kill();
    m_verdict = "Stopped.";
    emit changed();
}

void NetDiag::finishStep(const QString &status, const QString &detail) {
    QVariantMap s = m_steps[m_index].toMap();
    s["status"] = status;
    s["detail"] = detail;
    m_steps[m_index] = s;
    // Past a failure, the next steps can only fail the same way.
    if (status == "fail") {
        const QString id = s.value("id").toString();
        m_verdict = id == "link" ? "Not connected." : id == "gateway" ? "This computer can't reach the router."
                  : id == "internet" ? "The router has no working internet connection." : id == "dns" ? "DNS is the problem."
                  : "The connection works, but something is in the way.";
        for (int i = m_index + 1; i < m_steps.size(); ++i) {
            QVariantMap rest = m_steps[i].toMap();
            rest["status"] = "skip";
            m_steps[i] = rest;
        }
        m_index = -1;
        emit changed();
        return;
    }
    emit changed();
    next();
}

void NetDiag::next() {
    ++m_index;
    if (m_index >= m_steps.size()) {
        m_index = -1;
        bool warned = false;
        for (const auto &s : m_steps)
            warned = warned || s.toMap().value("status") == "warn";
        m_verdict = warned ? "Working, with a warning above." : "Everything answers.";
        emit changed();
        return;
    }
    QVariantMap s = m_steps[m_index].toMap();
    s["status"] = "running";
    m_steps[m_index] = s;
    emit changed();
    const QString id = s.value("id").toString();
    if (id == "link") {
        m_proc.start("ip", {"-j", "addr"});
    } else if (id == "gateway") {
        if (m_gateway.isEmpty()) {
            finishStep("fail", "There's no default route, so no router to reach.");
            return;
        }
        m_proc.start("ping", {"-n", "-c", "4", "-i", "0.3", "-W", "2", m_gateway});
    } else if (id == "internet") {
        m_proc.start("ping", {"-n", "-c", "4", "-i", "0.3", "-W", "3", "9.9.9.9"});
    } else if (id == "dns") {
        m_proc.start("getent", {"ahosts", "archlinux.org"});
    } else if (id == "portal") {
        // Arch's own check page: plain HTTP on purpose, so a portal can show.
        m_proc.start("curl", {"--silent", "--max-time", "8", "http://ping.archlinux.org/nm-check.txt"});
    } else if (id == "mtu") {
        m_proc.start("tracepath", {"-n", "-m", "12", "9.9.9.9"});
    }
}
