// Copied from REKTify (src/helperstream.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_helperstream.h"

#include <algorithm>

void HelperStream::feed(const QByteArray &bytes) {
    m_buffer += bytes;
    qsizetype newline;
    while ((newline = m_buffer.indexOf('\n')) >= 0) {
        line(QString::fromUtf8(m_buffer.left(newline)));
        m_buffer.remove(0, newline + 1);
    }
}

void HelperStream::finish() {
    if (!m_buffer.isEmpty()) {
        line(QString::fromUtf8(m_buffer));
        m_buffer.clear();
    }
}

void HelperStream::reset() {
    m_buffer.clear();
    m_checkId.clear();
    m_evidence.clear();
    m_inReport = false;
    m_section.clear();
    m_report.clear();
    m_sawHeader = false;
}

void HelperStream::line(const QString &text) {
    if (text.startsWith("| ") || text == "|") {
        const QString content = text.mid(2);
        if (m_inReport)
            m_report << content;
        else if (!m_checkId.isEmpty())
            m_evidence << content;
        else
            emit output(content);
        return;
    }
    if (!text.startsWith("@@")) {
        // Anything unframed came from pkexec or the shell itself, not a script.
        if (!text.trimmed().isEmpty())
            emit output(text);
        return;
    }

    const QStringList parts = text.mid(2).split(' ', Qt::SkipEmptyParts);
    const QString tag = parts.value(0);

    if (tag == "REKTIFY") {
        m_sawHeader = true;
        bool root = false;
        int total = 0;
        for (const auto &part : parts.mid(2)) {
            if (part.startsWith("root="))
                root = part.mid(5) == "1";
            else if (part.startsWith("total="))
                total = part.mid(6).toInt();
        }
        emit header(root, total);
    } else if (tag == "CHECK") {
        m_checkId = parts.value(1);
        m_evidence.clear();
        emit checkStarted(m_checkId);
    } else if (tag == "RESULT") {
        CheckResult result;
        result.id = parts.value(1);
        result.code = parts.value(2).toInt();
        result.hasBackup = parts.value(3) == "1";
        result.evidence = m_evidence.join('\n');
        m_checkId.clear();
        m_evidence.clear();
        emit checkFinished(result);
    } else if (tag == "FIXING") {
        m_sawHeader = true;
        emit fixStarted(parts.value(1));
    } else if (tag == "FIX") {
        m_sawHeader = true;
        emit fixFinished(parts.value(1), parts.value(2).toInt());
    } else if (tag == "REVERTING") {
        m_sawHeader = true;
    } else if (tag == "REVERT") {
        emit reverted(parts.value(1), parts.value(2).toInt());
    } else if (tag == "RESTORING") {
        m_sawHeader = true;
        emit restoreStarted(parts.value(1));
    } else if (tag == "RESTORE") {
        emit restored(parts.value(2), parts.value(1).toInt());
    } else if (tag == "INSTALL") {
        m_sawHeader = true;
        emit installed(parts.value(1), parts.value(2).toInt());
    } else if (tag == "LYNIS") {
        m_sawHeader = true;
        if (parts.value(1) == "missing")
            emit lynisMissing();
    } else if (tag == "LYNIS-REPORT") {
        m_inReport = true;
        m_report.clear();
    } else if (tag == "LYNIS-END") {
        m_inReport = false;
        emit lynisReport(m_report.join('\n'));
    } else if (tag == "RKHUNTER") {
        m_sawHeader = true;
        if (parts.value(1) == "missing") {
            emit rkhunterMissing();
        } else {
            QString version;
            bool baseline = false;
            for (const auto &part : parts.mid(2)) {
                if (part.startsWith("version="))
                    version = part.mid(8);
                else if (part.startsWith("baseline="))
                    baseline = part.mid(9) == "1";
            }
            emit rkhunterStarted(version, baseline);
        }
    } else if (tag == "RKHUNTER-REPORT") {
        m_inReport = true;
        m_report.clear();
    } else if (tag == "RKHUNTER-END") {
        m_inReport = false;
        emit rkhunterReport(m_report.join('\n'), parts.value(1).toInt());
    } else if (tag == "RKHUNTER-PKG") {
        // "@@RKHUNTER-PKG verdict package path"; the path may hold spaces.
        const QString rest = text.mid(2);
        const qsizetype pathAt = rest.indexOf(" /");
        emit rkhunterPackage(parts.value(1), parts.value(2), pathAt < 0 ? QString() : rest.mid(pathAt + 1));
    } else if (tag == "SECTION") {
        m_sawHeader = true;
        m_section = parts.value(1);
        m_inReport = true;
        m_report.clear();
    } else if (tag == "SECTION-END") {
        m_inReport = false;
        emit section(m_section, m_report.join('\n'));
        m_section.clear();
        m_report.clear();
    } else if (tag == "PKT") {
        emit packet(text.mid(QString("@@PKT ").size()));
    } else if (tag == "CAPTURE") {
        m_sawHeader = true;
        if (parts.value(1) == "missing")
            emit captureMissing();
        else if (parts.value(1) == "start")
            emit captureStarted(parts.value(2), parts.value(3), parts.value(4).toInt());
    } else if (tag == "CAPTURE-END") {
        emit captureFinished(parts.value(1).toInt());
    } else if (tag == "RKHUNTER-BASELINE") {
        m_sawHeader = true;
        emit rkhunterBaseline(parts.value(1).toInt());
    } else if (tag == "ERROR") {
        m_sawHeader = true;
        emit error(text.mid(QString("@@ERROR ").size()));
    }
}

LynisReport parseLynisReport(const QString &text) {
    LynisReport report;
    for (const auto &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        const qsizetype eq = line.indexOf('=');
        if (eq <= 0 || line.startsWith('#'))
            continue;
        const QString key = line.left(eq);
        const QString value = line.mid(eq + 1);

        if (key == "hardening_index") {
            report.hardeningIndex = value.toInt();
        } else if (key == "lynis_version") {
            report.version = value;
        } else if (key == "report_datetime_start") {
            report.started = value;
        } else if (key == "lynis_tests_done") {
            report.testsPerformed = value.toInt();
        } else if (key == "warning[]" || key == "suggestion[]") {
            // TEST-ID|text|details|solution| — "-" marks an empty field.
            const QStringList fields = value.split('|');
            auto field = [&](int i) {
                const QString f = fields.value(i).trimmed();
                return f == "-" ? QString() : f;
            };
            LynisItem item;
            item.kind = key == "warning[]" ? "warning" : "suggestion";
            item.test = field(0);
            item.text = field(1);
            item.details = field(2);
            item.solution = field(3);
            report.items << item;
        }
    }
    // Warnings first: Lynis means them as "fix this", suggestions as "consider".
    std::stable_sort(report.items.begin(), report.items.end(),
                     [](const LynisItem &a, const LynisItem &b) { return a.kind == "warning" && b.kind != "warning"; });
    return report;
}

QVector<RkhunterWarning> parseRkhunterWarnings(const QString &text) {
    QVector<RkhunterWarning> out;
    for (const auto &line : text.split('\n')) {
        if (line.startsWith("W ")) {
            RkhunterWarning w;
            w.text = line.mid(2).trimmed();
            out << w;
        } else if (line.startsWith("+ ") && !out.isEmpty()) {
            auto &details = out.last().details;
            details += (details.isEmpty() ? "" : "\n") + line.mid(2).trimmed();
        }
    }
    return out;
}

QVariantMap RkhunterReport::toMap() const {
    QVariantList list;
    for (const auto &w : warnings)
        list << QVariantMap{{"text", w.text}, {"details", w.details}, {"verdict", w.verdict},
                            {"package", w.package}, {"path", w.path}};
    return {{"version", version}, {"baseline", baseline}, {"code", code}, {"ranAt", ranAt}, {"warnings", list}};
}

RkhunterReport RkhunterReport::fromMap(const QVariantMap &m) {
    RkhunterReport r;
    r.version = m.value("version").toString();
    r.baseline = m.value("baseline").toBool();
    r.code = m.value("code", -1).toInt();
    r.ranAt = m.value("ranAt").toString();
    for (const auto &v : m.value("warnings").toList()) {
        const auto w = v.toMap();
        r.warnings << RkhunterWarning{w.value("text").toString(), w.value("details").toString(),
                                      w.value("verdict").toString(), w.value("package").toString(),
                                      w.value("path").toString()};
    }
    return r;
}
