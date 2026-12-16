// REKTify's own suite: the checklist, helper framing, network parsers, rule
// and sandbox generators, scans and the report. (The page host is tested in
// rektify_tests.cpp.)
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QSignalSpy>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

#include "rektify/rk_backend.h"
#include "rektify/rk_catalog.h"
#include "rektify/rk_filepicker.h"
#include "rektify/rk_findingsmodel.h"
#include "rektify/rk_helperstream.h"
#include "rektify/rk_hub.h"
#include "rektify/rk_isolation.h"
#include "rektify/rk_netparse.h"
#include "rektify/rk_network.h"
#include "rektify/rk_portscanner.h"
#include "rektify/rk_rulegen.h"
#include "rektify/rk_securityreport.h"
#include "rektify/rk_sources.h"
#include "rektify/rk_theme.h"

namespace {

void writeFile(const QString &path, const QByteArray &content, bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();
    if (executable)
        file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
}

void addCheck(const QString &dir, const QString &id, const QByteArray &severity, bool fix) {
    writeFile(dir + "/" + id + "/meta.json",
              R"({"title": "Title )" + id.toUtf8() + R"(", "category": "Kernel", "severity": ")" + severity +
                  R"(", "remediation": ["Step one", "Step `two`"], "lynis": ["KRNL-6000"], "fixCaution": ")" +
                  (id == "C-CAUTION" ? "Careful" : "") + R"("})");
    writeFile(dir + "/" + id + "/check.sh", "exit 0\n");
    if (fix)
        writeFile(dir + "/" + id + "/fix.sh", "echo fixing " + id.toUtf8() + "\n");
}

// A stand-in for rektify-helper that answers in its framing, so the backend
// can be exercised without root or real checks.
const QByteArray kFakeHelper = R"(#!/bin/bash
case $1 in
audit)
    shift
    ids=${*:-A-PASS B-FAIL C-CAUTION D-NA}
    set -- $ids
    echo "@@REKTIFY 1 root=0 total=$#"
    for id in "$@"; do
        echo "@@CHECK $id"
        case $id in
            A-PASS) echo "| all good"; code=0 ;;
            B-FAIL) echo "| [FAIL] something"; code=$([ -f "$(dirname "$0")/fixed" ] && echo 0 || echo 1) ;;
            C-CAUTION) code=1 ;;
            D-NA) code=2 ;;
            *) code=3 ;;
        esac
        echo "@@RESULT $id $code 0"
    done
    echo "@@DONE" ;;
restore-file)
    shift
    echo "@@REKTIFY 1 root=1 total=$#"
    for path in "$@"; do
        echo "@@RESTORING $path"; echo "| reinstalling the owner of $path"
        case $path in /usr/*) echo "@@RESTORE 0 $path" ;; *) echo "@@RESTORE 65 $path" ;; esac
    done
    echo "@@DONE" ;;
fix)
    shift
    for id in "$@"; do
        echo "@@FIXING $id"; echo "| changing $id"
        touch "$(dirname "$0")/fixed"
        echo "@@FIX $id 0"
    done
    echo "@@DONE" ;;
esac
)";

class FakePicker : public RektifyFilePicker {
public:
    QString path;
    void saveFile(const QString &, const QString &, std::function<void(const QString &, const QString &)> done) override {
        done(path, {});
    }
};

}  // namespace

class REKTifyTests : public QObject {
    Q_OBJECT

private slots:
    void catalogLoadsChecks() {
        QTemporaryDir dir;
        addCheck(dir.path(), "B-FAIL", "high", true);
        addCheck(dir.path(), "A-PASS", "low", false);
        QDir().mkpath(dir.path() + "/not-a-check");

        QString error;
        const auto checks = Catalog::load(dir.path(), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(checks.size(), 2);
        QCOMPARE(checks[0].id, QString("A-PASS"));
        QVERIFY(!checks[0].hasFix);
        QCOMPARE(checks[1].severity, QString("high"));
        QVERIFY(checks[1].hasFix);
        QCOMPARE(checks[1].fixScript, QString("echo fixing B-FAIL\n"));
        QCOMPARE(checks[1].remediation, QStringList({"Step one", "Step `two`"}));
        QCOMPARE(checks[1].lynis, QStringList{"KRNL-6000"});
    }

    void catalogReportsBrokenMetadata() {
        QTemporaryDir dir;
        writeFile(dir.path() + "/BROKEN/meta.json", "{ not json");
        writeFile(dir.path() + "/BROKEN/check.sh", "exit 0\n");
        QString error;
        QVERIFY(Catalog::load(dir.path(), &error).isEmpty());
        QVERIFY(error.contains("BROKEN"));
        QVERIFY(Catalog::load(dir.path() + "/missing", &error).isEmpty());
        QVERIFY(error.contains("missing"));
    }

    void severitiesOrderAndWeigh() {
        QVERIFY(Catalog::severityRank("critical") < Catalog::severityRank("high"));
        QVERIFY(Catalog::severityRank("low") < Catalog::severityRank("info"));
        QCOMPARE(Catalog::severityWeight("info"), 0);
        QVERIFY(Catalog::severityWeight("high") > Catalog::severityWeight("medium"));
    }

    void streamParsesSplitChunks() {
        HelperStream stream;
        QSignalSpy header(&stream, &HelperStream::header);
        QList<CheckResult> results;
        connect(&stream, &HelperStream::checkFinished, this, [&](const CheckResult &r) { results << r; });

        const QByteArray out = "@@REKTIFY 1 root=1 total=2\n@@CHECK X\n| line one\n| line two\n@@RESULT X 1 1\n"
                               "@@CHECK Y\n@@RESULT Y 0 0\n@@DONE\n";
        // Feed it a few bytes at a time, as a pipe would.
        for (int i = 0; i < out.size(); i += 7)
            stream.feed(out.mid(i, 7));
        stream.finish();

        QCOMPARE(header.count(), 1);
        QCOMPARE(header[0][0].toBool(), true);
        QCOMPARE(header[0][1].toInt(), 2);
        QCOMPARE(results.size(), 2);
        QCOMPARE(results[0].id, QString("X"));
        QCOMPARE(results[0].code, 1);
        QVERIFY(results[0].hasBackup);
        QCOMPARE(results[0].evidence, QString("line one\nline two"));
        QCOMPARE(results[1].evidence, QString());
        QVERIFY(stream.sawHeader());
    }

    void streamReportsFixesErrorsAndLynis() {
        HelperStream stream;
        QSignalSpy fixed(&stream, &HelperStream::fixFinished);
        QSignalSpy errors(&stream, &HelperStream::error);
        QSignalSpy output(&stream, &HelperStream::output);
        QSignalSpy report(&stream, &HelperStream::lynisReport);

        stream.feed("@@FIXING A\n| doing it\n@@FIX A 0\n@@FIX B 3\n@@ERROR Unknown check: Z\n"
                    "@@LYNIS start\n| [+] Boot\n@@LYNIS-REPORT\n| hardening_index=61\n@@LYNIS-END\n");
        QCOMPARE(fixed.count(), 2);
        QCOMPARE(fixed[1][1].toInt(), 3);
        QCOMPARE(errors[0][0].toString(), QString("Unknown check: Z"));
        QCOMPARE(output.count(), 2);
        QCOMPARE(report[0][0].toString(), QString("hardening_index=61"));
    }

    void lynisReportParses() {
        const auto report = parseLynisReport(
            "# Lynis report\nlynis_version=3.1.4\nhardening_index=67\nlynis_tests_done=254\n"
            "suggestion[]=SSH-7408|Consider hardening SSH configuration|AllowTcpForwarding (set YES to NO)|-|\n"
            "warning[]=PKGS-7322|Found vulnerable packages|-|Update your system|\n"
            "details[]=ignored|\n");
        QCOMPARE(report.version, QString("3.1.4"));
        QCOMPARE(report.hardeningIndex, 67);
        QCOMPARE(report.testsPerformed, 254);
        QCOMPARE(report.items.size(), 2);
        QCOMPARE(report.items[0].kind, QString("warning"));  // warnings sort first
        QCOMPARE(report.items[0].details, QString());        // "-" means empty
        QCOMPARE(report.items[0].solution, QString("Update your system"));
        QCOMPARE(report.items[1].test, QString("SSH-7408"));
        QCOMPARE(report.items[1].details, QString("AllowTcpForwarding (set YES to NO)"));
    }

    void modelSortsAndFilters() {
        auto make = [](const QString &id, const QString &severity) {
            Check c;
            c.id = id;
            c.title = id;
            c.severity = severity;
            return c;
        };
        const Check low = make("LOW", "low"), high = make("HIGH", "high"), passing = make("OK", "critical");
        FindingsModel model;
        model.setChecks({low, passing, high});
        model.setFilter("all");
        QCOMPARE(model.rowCount(), 3);

        model.setResult({"LOW", 1, {}, false});
        model.setResult({"HIGH", 1, {}, false});
        model.setResult({"OK", 0, {}, false});
        QCOMPARE(model.idAt(0), QString("HIGH"));  // failures first, worst first
        QCOMPARE(model.idAt(1), QString("LOW"));
        QCOMPARE(model.idAt(2), QString("OK"));

        model.setFilter("attention");
        QCOMPARE(model.rowCount(), 2);
        model.setFilter("passed");
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.data(model.index(0), FindingsModel::StatusRole).toString(), QString("pass"));
        QCOMPARE(model.indexOf("LOW"), -1);
        QCOMPARE(FindingsModel::statusFor(3), QString("root"));
        QCOMPARE(FindingsModel::statusFor(42), QString("error"));
    }

    void backendAuditsAndScores() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "A-PASS", "high", false);
        addCheck(dir.path() + "/checks", "B-FAIL", "high", true);
        addCheck(dir.path() + "/checks", "C-CAUTION", "low", true);
        addCheck(dir.path() + "/checks", "D-NA", "medium", false);
        writeFile(dir.path() + "/helper", kFakeHelper, true);

        Backend backend(dir.path() + "/helper", dir.path() + "/checks");
        QCOMPARE(backend.message(), QString());
        QCOMPARE(backend.score(), -1);

        QSignalSpy busy(&backend, &Backend::busyChanged);
        backend.runAudit(false);
        QVERIFY(backend.busy());
        QTRY_VERIFY(!backend.busy());

        QVERIFY(backend.audited());
        QVERIFY(!backend.privileged());
        const auto counts = backend.counts();
        QCOMPARE(counts["pass"].toInt(), 1);
        QCOMPARE(counts["fail"].toInt(), 2);
        QCOMPARE(counts["na"].toInt(), 1);
        QCOMPARE(counts["fixable"].toInt(), 2);
        // high pass (6) out of high pass + high fail + low fail (6 + 6 + 1).
        QCOMPARE(backend.score(), 46);

        const auto details = backend.details("B-FAIL");
        QCOMPARE(details["status"].toString(), QString("fail"));
        QCOMPARE(details["evidence"].toString(), QString("[FAIL] something"));

        const auto fixable = backend.fixableFailures();
        QCOMPARE(fixable.size(), 2);
        QCOMPARE(fixable[0].toMap()["id"].toString(), QString("B-FAIL"));  // high before low
        QCOMPARE(fixable[1].toMap()["caution"].toString(), QString("Careful"));

        const QString md = backend.reportMarkdown();
        QVERIFY(md.contains("## Needs attention"));
        QVERIFY(md.contains("### Title B-FAIL"));
        QVERIFY(md.contains("1. Step one"));
        QVERIFY(md.contains("Hardening score: 46/100"));
    }

    void backendFixesThenRechecks() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "B-FAIL", "high", true);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        // A pkexec that just runs the command, as if authorization succeeded.
        writeFile(dir.path() + "/pkexec", "#!/bin/sh\nexec \"$@\"\n", true);

        Backend backend(dir.path() + "/helper", dir.path() + "/checks", nullptr, dir.path() + "/pkexec");
        backend.runAudit(true);
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.details("B-FAIL")["status"].toString(), QString("fail"));

        QSignalSpy done(&backend, &Backend::operationFinished);
        backend.applyFixes({"B-FAIL", "NOT-A-CHECK"});
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0][0].toString(), QString("fix"));
        QVERIFY(done[0][1].toBool());
        QVERIFY(backend.log().contains("changing B-FAIL"));
        // The fix is followed by a re-check that now passes.
        QTRY_COMPARE(backend.details("B-FAIL")["status"].toString(), QString("pass"));
        QTRY_VERIFY(!backend.busy());
    }

    void backendReportsCancelledAuthorization() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "A-PASS", "high", false);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        writeFile(dir.path() + "/pkexec", "#!/bin/sh\nexit 126\n", true);

        Backend backend(dir.path() + "/helper", dir.path() + "/checks", nullptr, dir.path() + "/pkexec");
        backend.runAudit(true);
        QTRY_VERIFY(!backend.busy());
        QVERIFY(!backend.audited());
        QVERIFY(backend.messageIsError());
        QVERIFY(backend.message().contains("cancelled"));
    }

    void backendExportsReport() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "B-FAIL", "high", true);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        FakePicker picker;
        picker.path = dir.path() + "/out/report.md";
        QDir().mkpath(dir.path() + "/out");

        Backend backend(dir.path() + "/helper", dir.path() + "/checks", &picker);
        backend.runAudit(false);
        QTRY_VERIFY(!backend.busy());
        backend.exportReport();
        QFile report(picker.path);
        QVERIFY(report.open(QIODevice::ReadOnly));
        QVERIFY(report.readAll().contains("Title B-FAIL"));
        QVERIFY(backend.message().contains("Saved"));
    }

    void backendLinksLynisToChecks() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "B-FAIL", "high", true);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        Backend backend(dir.path() + "/helper", dir.path() + "/checks");
        backend.loadLynisReport("hardening_index=70\nwarning[]=KRNL-6000|Kernel settings differ|-|-|\n");
        QCOMPARE(backend.lynisIndex(), 70);
        const auto items = backend.lynisItems();
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].toMap()["related"].toString(), QString("B-FAIL"));
        QCOMPARE(items[0].toMap()["url"].toString(), QString("https://cisofy.com/lynis/controls/KRNL-6000/"));
        QCOMPARE(backend.details("B-FAIL")["lynisMatches"].toList().size(), 1);
    }

    void backendReportsMissingHelper() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "A-PASS", "high", false);
        Backend backend(dir.path() + "/nope", dir.path() + "/checks");
        QVERIFY(backend.messageIsError());
        QVERIFY(backend.message().contains("helper"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        RektifyTheme theme(dir.path());
        QCOMPARE(theme.accent(), QString(RektifyTheme::brandAccent));
        QCOMPARE(theme.accentForeground(), QString("black"));
        theme.setFollowOmarchy(true);
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        RektifyTheme theme(dir.path());
        QCOMPARE(theme.accent(), QString(RektifyTheme::brandAccent));
        theme.setFollowOmarchy(true);
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    // -- The hub ----------------------------------------------------------

    void wazuhResponsesParse() {
        const QByteArray sca = R"({"data": {"affected_items": [
            {"result": "failed", "title": "CIS 5.2.4 - Ensure SSH X11 forwarding is disabled", "id": 4003,
             "policy_id": "cis_arch_linux", "file": "/etc/ssh/sshd_config", "remediation": "Set X11Forwarding no",
             "rationale": "x\n", "description": "d", "compliance": [{"key": "cis", "value": "5.2.4"}, {"key": "pci_dss", "value": "2.2"}]},
            {"result": "passed", "title": "ignored", "id": 1, "policy_id": "p"}]}})";
        const auto checks = Sources::parseScaChecks(sca);
        QCOMPARE(checks.size(), 1);
        QCOMPARE(checks[0].id, 4003);
        QCOMPARE(checks[0].cis, QStringList{"5.2.4"});
        QCOMPARE(checks[0].rationale, QString("x"));

        const auto policies = Sources::parseScaPolicies(R"({"data": {"affected_items": [
            {"policy_id": "cis_arch_linux", "name": "CIS Benchmark for Arch Linux", "score": 51, "pass": 67, "fail": 64,
             "invalid": 6, "total_checks": 137, "end_scan": "2026-10-28T00:37:28+00:00"}]}})");
        QCOMPARE(policies.size(), 1);
        QCOMPARE(policies[0].score, 51);
        QCOMPARE(policies[0].total, 137);

        const auto files = Sources::parseFim(R"({"data": {"affected_items": [
            {"file": "/usr/bin/sudo", "changes": 3, "sha256": "ab", "type": "file", "perm": "rwsr-xr-x", "uname": "root"},
            {"file": "HKEY_LOCAL_MACHINE", "type": "registry_key"}]}})");
        QCOMPARE(files.size(), 1);
        QCOMPARE(files[0].changes, 3);

        const QByteArray agents = R"({"data": {"affected_items": [{"id": "000", "name": "wazuh.manager"}, {"id": "001", "name": "oma"}]}})";
        QCOMPARE(Sources::parseAgentId(agents, "oma"), QString("001"));
        QCOMPARE(Sources::parseAgentId(agents, "other"), QString());
    }

    void archAuditParses() {
        QString error;
        const auto list = Sources::parseArchAudit(R"([
            {"name":"AVG-2901","packages":["pam"],"status":"Vulnerable","type":"arbitrary filesystem access","severity":"High","fixed":null,"issues":["CVE-2025-6020"]},
            {"name":"AVG-1","packages":["a","b"],"status":"Fixed","type":"unknown","severity":"Unknown","fixed":"1.2-1","issues":["CVE-1","CVE-2"]}])", &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].fixed, QString());
        QCOMPARE(list[1].fixed, QString("1.2-1"));
        QCOMPARE(list[1].packages.size(), 2);
        QCOMPARE(Sources::advisorySeverity("High"), QString("high"));
        QCOMPARE(Sources::advisorySeverity("Unknown"), QString("medium"));
        QVERIFY(Sources::parseArchAudit("error: could not fetch", &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void publicKeyPinMatchesOpenssl() {
        // openssl x509 -pubkey | openssl pkey -pubin -outform der | sha256 | base64
        const QByteArray pem = "-----BEGIN CERTIFICATE-----\n"
            "MIIBgzCCASmgAwIBAgIUJ2Zwa9BeFtqjPW4r/bxzXYpZfeEwCgYIKoZIzj0EAwIw\n"
            "FzEVMBMGA1UEAwwMaHlwcnNlYy10ZXN0MB4XDTI2MTAyODAyMzgyNFoXDTM2MTAy\n"
            "NTAyMzgyNFowFzEVMBMGA1UEAwwMaHlwcnNlYy10ZXN0MFkwEwYHKoZIzj0CAQYI\n"
            "KoZIzj0DAQcDQgAEC2XQm/Dqhs5NoJBWSUTuCu91MTosTcOkC6nzQuQ2tjtOurEo\n"
            "ujjDIxLV8z6E3DL6eg/BCbYcagOsqd7+syVDyaNTMFEwHQYDVR0OBBYEFATx95Mn\n"
            "Q/Lz8YIW722D+G2w2wWsMB8GA1UdIwQYMBaAFATx95MnQ/Lz8YIW722D+G2w2wWs\n"
            "MA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDSAAwRQIhAI9VteJPbAAW+6rb\n"
            "qtAyVSpKrZpCeEv13Ev6KF3jaxeDAiAEdbJ+989o/dbA036SGfB5zdWfq1BkllYc\n"
            "Et5iTne1hg==\n-----END CERTIFICATE-----\n";
        const auto certs = QSslCertificate::fromData(pem, QSsl::Pem);
        QCOMPARE(certs.size(), 1);
        QCOMPARE(Sources::publicKeyPin(certs.first()), QString("sha256//z2x4PY4Rw4dF97QSorLR3fmpMOdke2LBMKxXU3dFrMc="));
        QCOMPARE(Sources::publicKeyPin(QSslCertificate()), QString());
    }

    // Every REKTify check the Wazuh map names must exist, or a finding would
    // point at a fix that isn't there.
    void scaMapNamesRealChecks() {
        QFile file(":/wazuh-sca.json");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto map = Sources::parseScaMap(file.readAll());
        QVERIFY(map.size() > 50);
        QString error;
        const auto catalog = Catalog::load(QStringLiteral(OMACRAFT_SOURCE_DIR) + "/packaging/helpers/rektify/checks", &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QStringList ids;
        for (const auto &c : catalog)
            ids << c.id;
        const QStringList relations{"fixes", "dropin", "default", "equivalent", "partial", "conflict", "na"};
        for (auto it = map.begin(); it != map.end(); ++it) {
            QVERIFY2(relations.contains(it->relation), qPrintable(it.key() + " has relation " + it->relation));
            for (const auto &id : it->checks)
                QVERIFY2(ids.contains(id), qPrintable(it.key() + " names unknown check " + id));
            if (it->relation != "fixes")
                QVERIFY2(!it->note.isEmpty(), qPrintable(it.key() + " needs a note explaining it"));
        }
        QCOMPARE(map.value("cis_arch_linux:4003").checks, QStringList{"SSH-OPTIONS"});
    }

    void streamParsesRkhunter() {
        HelperStream stream;
        QSignalSpy started(&stream, &HelperStream::rkhunterStarted);
        QSignalSpy report(&stream, &HelperStream::rkhunterReport);
        QSignalSpy pkg(&stream, &HelperStream::rkhunterPackage);
        QSignalSpy baseline(&stream, &HelperStream::rkhunterBaseline);
        stream.feed("@@RKHUNTER start version=1.4.6 baseline=0\n| Checking system commands...\n@@RKHUNTER-REPORT\n"
                    "| W The file properties have changed:\n| + File: /usr/bin/ls\n@@RKHUNTER-END 1\n"
                    "@@RKHUNTER-PKG modified coreutils /usr/bin/ls\n@@RKHUNTER-BASELINE 0\n");
        QCOMPARE(started[0][0].toString(), QString("1.4.6"));
        QCOMPARE(started[0][1].toBool(), false);
        QCOMPARE(report[0][1].toInt(), 1);
        const auto warnings = parseRkhunterWarnings(report[0][0].toString());
        QCOMPARE(warnings.size(), 1);
        QCOMPARE(warnings[0].details, QString("File: /usr/bin/ls"));
        QCOMPARE(pkg[0][0].toString(), QString("modified"));
        QCOMPARE(pkg[0][2].toString(), QString("/usr/bin/ls"));
        QCOMPARE(baseline[0][0].toInt(), 0);
    }

    void rkhunterWarningsBecomeChecklistItems() {
        RkhunterReport r;
        r.code = 1;
        r.baseline = false;
        r.ranAt = "2026-10-28T09:00:00";
        r.warnings = {
            {"The command '/usr/bin/egrep' has been replaced by a script: /usr/bin/egrep: POSIX shell script", {}, "ok", "grep", "/usr/bin/egrep"},
            {"The file properties have changed:", "File: /usr/bin/ls", "modified", "coreutils", "/usr/bin/ls"},
            {"Hidden file found: /etc/.updated: ASCII text", {}, {}, {}, {}},
            {"Possible rootkit files or directories found: Ebury", {}, {}, {}, {}},
        };
        // Saved and loaded again, as the hub does between runs.
        const auto items = Checklist::rkhunterItems(RkhunterReport::fromMap(r.toMap()));
        QCOMPARE(items.size(), 5);
        auto find = [&](const QString &prefix) {
            for (const auto &i : items)
                if (i.title.startsWith(prefix))
                    return i;
            return HubItem{};
        };
        QCOMPARE(find("rkhunter has no baseline").action, QString("baseline"));
        QCOMPARE(find("Replaced by a script: /usr/bin/egrep").state, QString("explained"));
        const HubItem ls = find("Changed binary: /usr/bin/ls");
        QCOMPARE(ls.severity, QString("critical"));
        QCOMPARE(ls.action, QString("restore"));
        QCOMPARE(ls.path, QString("/usr/bin/ls"));
        QCOMPARE(find("Hidden file found").state, QString("explained"));
        QCOMPARE(find("Possible rootkit").severity, QString("critical"));
        QCOMPARE(find("Possible rootkit").state, QString("open"));
        // Keys stay the same from one scan to the next, so "reviewed" sticks.
        QCOMPARE(Checklist::rkhunterItems(r)[3].key, items[3].key);
    }

    static QString fixture(const QString &name) {
        QFile f(QStringLiteral(OMACRAFT_SOURCE_DIR) + "/tests/rektify-fixtures/" + name);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }

    void socketsParse() {
        const auto s = Net::parseSockets(
            "tcp LISTEN 0 4096 127.0.0.1:55000 0.0.0.0:* users:((\"docker-proxy\",pid=1234,fd=4))\n"
            "tcp LISTEN 0 128 [::]:22 [::]:*\n"
            "udp UNCONN 0 0 127.0.0.53%lo:53 0.0.0.0:* users:((\"systemd-resolve\",pid=600,fd=12))\n"
            "udp UNCONN 0 0 [fe80::1]%wlan0:546 [::]:*\n"
            "tcp ESTAB 0 0 192.168.1.5%wlan0:51234 93.184.216.34:80 users:((\"curl\",pid=99,fd=3))\n");
        QCOMPARE(s.size(), 5);
        QCOMPARE(s[0].process, QString("docker-proxy"));
        QCOMPARE(s[0].pid, 1234);
        QVERIFY(s[0].loopbackOnly());
        QVERIFY(s[1].allInterfaces() && s[1].listening());
        QCOMPARE(s[2].localIface, QString("lo"));
        QVERIFY(s[2].loopbackOnly());
        QCOMPARE(s[3].local, QString("fe80::1"));
        QCOMPARE(s[3].localPort, 546);
        QCOMPARE(s[4].peer, QString("93.184.216.34"));
        QCOMPARE(s[4].peerPort, 80);
        QVERIFY(!s[4].listening());
    }

    void countersParse() {
        const auto snmp = Net::parseSnmp("Tcp: RtoAlgorithm InSegs OutSegs\nTcp: 1 100 90\nUdp: InDatagrams\nUdp: 7\n");
        QCOMPARE(snmp.value("Tcp.InSegs"), 100);
        QCOMPARE(snmp.value("Udp.InDatagrams"), 7);
        const auto dev = Net::parseNetDev("Inter-|   Receive |  Transmit\n face |bytes packets|bytes\n"
                                          "wlan0: 1000 10 0 0 0 0 0 0 2000 20 0 0 0 0 0 0\n");
        QCOMPARE(dev.size(), 1);
        QCOMPARE(dev[0].rxBytes, 1000);
        QCOMPARE(dev[0].txBytes, 2000);
    }

    void packetsParse() {
        Net::Packet p;
        QVERIFY(Net::parsePacket("1698400000.123456 IP 192.168.1.5.51234 > 1.1.1.1.53: 12345+ A? example.com. (29)", &p));
        QCOMPARE(p.proto, QString("DNS"));
        QCOMPARE(p.src, QString("192.168.1.5"));
        QCOMPARE(p.sport, 51234);
        QCOMPARE(p.dport, 53);
        QCOMPARE(p.length, 29);
        QVERIFY(p.plaintext);
        QVERIFY(Net::parsePacket("1698400000.2 wlan0 Out IP6 2600::1.443 > 2600::2.55555: Flags [P.], seq 1:100, ack 1, win 501, length 99", &p));
        QCOMPARE(p.proto, QString("TLS"));
        QCOMPARE(p.direction, QString("Out"));
        QCOMPARE(p.src, QString("2600::1"));
        QCOMPARE(p.length, 99);
        QVERIFY(!p.plaintext);
        QVERIFY(Net::parsePacket("1698400000.3 IP 10.0.0.2.40000 > 10.0.0.9.80: Flags [S], seq 1, win 64240, length 0", &p));
        QCOMPARE(p.proto, QString("HTTP"));
        QVERIFY(Net::parsePacket("1698400000.4 IP 192.168.1.5 > 8.8.8.8: ICMP echo request, id 1, seq 1, length 64", &p));
        QCOMPARE(p.proto, QString("ICMP"));
        QCOMPARE(p.sport, -1);
        QVERIFY(Net::parsePacket("1698400000.5 ARP, Request who-has 192.168.1.1 tell 192.168.1.5, length 28", &p));
        QCOMPARE(p.proto, QString("ARP"));
        QVERIFY(Net::parsePacket("1698400000.6 IP 1.2.3.4.443 > 192.168.1.5.50000: UDP, length 1200", &p));
        QCOMPARE(p.proto, QString("QUIC"));
        QVERIFY(!Net::parsePacket("tcpdump: listening on wlan0, link-type EN10MB", &p));
    }

    void firewallParses() {
        const auto r = Net::parseFirewallSections({{"services", fixture("services.txt")}, {"nft", fixture("nft.json")},
                                                    {"iptables", fixture("iptables-save.txt")}, {"ufw", fixture("ufw-status.txt")},
                                                    {"resolvectl", fixture("resolvectl.txt")}});
        QVERIFY(r.collected);
        QCOMPARE(r.manager(), QString("ufw"));
        QVERIFY(r.ufw.active);
        QCOMPARE(r.ufw.defaultIn, QString("deny"));
        QCOMPARE(r.ufw.rules.size(), 5);
        QCOMPARE(r.ufw.rules[0].source, QString("192.168.1.0/24"));
        QCOMPARE(r.ufw.rules[0].comment, QString("ssh from lan"));
        QCOMPARE(r.ufw.rules[1].ports, QString("1714-1764"));
        QCOMPARE(r.ufw.rules[3].action, QString("drop"));
        QCOMPARE(r.ufw.rules[4].family, QString("ip6"));
        // nft: the native rules, not iptables-nft's opaque copies.
        int nft = 0;
        for (const auto &rule : r.rules) {
            if (rule.backend != "nftables")
                continue;
            ++nft;
            QVERIFY(!rule.text.contains("xt "));
        }
        QCOMPARE(nft, 4);
        auto find = [&](const QString &backend, const QString &needle) {
            for (const auto &rule : r.rules)
                if (rule.backend == backend && rule.text.contains(needle))
                    return rule;
            return Net::FwRule{};
        };
        QCOMPARE(find("nftables", "80, 443").ports, QString("80,443"));
        QCOMPARE(find("nftables", "80, 443").comment, QString("web"));
        QCOMPARE(find("nftables", "8000-8100").source, QString("10.0.0.0/8"));
        QCOMPARE(find("nftables", "8000-8100").action, QString("drop"));
        QCOMPARE(find("iptables", "multiport").ports, QString("1714-1764"));
        QCOMPARE(r.dns.dnssec, QString("no/unsupported"));
        QVERIFY(!r.dns.dnsOverTls);
        QVERIFY(r.dns.servers.contains("192.168.1.1"));

        QCOMPARE(Net::inboundVerdict(r, "tcp", 22), QString("allowed"));
        QCOMPARE(Net::inboundVerdict(r, "tcp", 5432), QString("allowed"));
        QCOMPARE(Net::inboundVerdict(r, "tcp", 23), QString("blocked"));
        QCOMPARE(Net::inboundVerdict(r, "tcp", 8080), QString("blocked"));
        QCOMPARE(Net::inboundVerdict(r, "udp", 1720), QString("allowed"));
        QCOMPARE(Net::inboundVerdict({}, "tcp", 22), QString("unknown"));
    }

    void addressesAndPortsValidate() {
        QString error;
        QCOMPARE(Net::expandTargets("192.168.1.0/24", &error).size(), 254);
        QVERIFY(error.isEmpty());
        QVERIFY(Net::expandTargets("8.8.8.8", &error).isEmpty());
        QVERIFY(!error.isEmpty());
        QVERIFY(Net::expandTargets("10.0.0.0/8", &error).isEmpty());   // too big
        QVERIFY(Net::expandTargets("example.com", &error).isEmpty());  // no lookups
        QCOMPARE(Net::expandTargets("100.64.1.2", &error), QStringList{"100.64.1.2"});
        QCOMPARE(Net::expandTargets("fd00::1", &error), QStringList{"fd00::1"});
        QCOMPARE(Net::parsePortList("22,80,8000-8002", &error), (QVector<int>{22, 80, 8000, 8001, 8002}));
        QVERIFY(Net::parsePortList("0", &error).isEmpty());
        QVERIFY(Net::parsePortList("9000-8000", &error).isEmpty());
        QVERIFY(Net::parsePortList("22;rm", &error).isEmpty());
        QVERIFY(Net::commonPorts().contains(6379));
    }

    void firewallRulesGenerate() {
        RuleGen::FirewallRule ssh;
        ssh.action = "allow";
        ssh.ports = "22";
        ssh.source = "192.168.1.0/24";
        ssh.iface = "wlan0";
        ssh.comment = "ssh from lan";
        RuleGen::FirewallRule db;
        db.action = "deny";
        db.proto = "any";
        db.ports = "5432,6379";
        RuleGen::FirewallRule limit;
        limit.action = "limit";
        limit.ports = "22";
        const auto o = RuleGen::firewall({ssh, db, limit});
        QVERIFY2(o.error.isEmpty(), qPrintable(o.error));
        QCOMPARE(o.files.size(), 4);
        auto content = [&](const QString &tool) {
            for (const auto &f : o.files)
                if (f.toMap()["tool"] == tool)
                    return f.toMap()["content"].toString();
            return QString();
        };
        QVERIFY(content("ufw").contains("sudo ufw allow in on wlan0 proto tcp from 192.168.1.0/24 to any port 22 comment 'ssh from lan'"));
        QVERIFY(content("ufw").contains("sudo ufw deny in proto tcp from any to any port 5432,6379"));
        QVERIFY(content("ufw").contains("sudo ufw deny in proto udp from any to any port 5432,6379"));
        QVERIFY(content("ufw").contains("sudo ufw limit in proto tcp from any to any port 22"));
        QVERIFY(content("nftables").contains("iifname \"wlan0\" ip saddr 192.168.1.0/24 tcp dport 22 counter accept comment \"ssh from lan\""));
        QVERIFY(content("nftables").contains("meta l4proto { tcp, udp } th dport { 5432, 6379 } counter drop"));
        QVERIFY(content("nftables").contains("limit rate over 6/minute"));
        QVERIFY(content("iptables").contains("sudo iptables -I INPUT 1 -i wlan0 -p tcp -s 192.168.1.0/24 --dport 22 -m comment --comment \"ssh from lan\" -j ACCEPT"));
        QVERIFY(content("iptables").contains("-m multiport --dports 5432,6379 -j DROP"));
        QVERIFY(content("iptables").contains("sudo ip6tables -I INPUT"));
        QVERIFY(content("firewalld").contains("--add-rich-rule='rule family=\"ipv4\" source address=\"192.168.1.0/24\" port port=\"22\" protocol=\"tcp\" accept'"));

        // Anything that could break out of the generated shell lines is refused.
        for (const auto &bad : QVector<QPair<QString, QString>>{{"comment", "x'; rm -rf / #"}, {"comment", "a\"b"},
                                                                 {"comment", "$(id)"}, {"ports", "22;id"}, {"ports", "70000"},
                                                                 {"source", "1.2.3.4; id"}, {"iface", "eth0;id"},
                                                                 {"action", "accept; id"}}) {
            RuleGen::FirewallRule r = ssh;
            if (bad.first == "comment") r.comment = bad.second;
            if (bad.first == "ports") r.ports = bad.second;
            if (bad.first == "source") r.source = bad.second;
            if (bad.first == "iface") r.iface = bad.second;
            if (bad.first == "action") r.action = bad.second;
            QVERIFY2(!RuleGen::firewall({r}).error.isEmpty(), qPrintable(bad.first + ": " + bad.second));
        }
        RuleGen::FirewallRule everything;
        everything.ports.clear();
        QVERIFY(!RuleGen::firewall({everything}).error.isEmpty());
    }

    void dnsSettingsGenerate() {
        RuleGen::DnsOptions d;
        auto o = RuleGen::dns(d);
        QVERIFY(o.error.isEmpty());
        const QString conf = o.files[0].toMap()["content"].toString();
        QVERIFY(conf.contains("DNSOverTLS=yes"));
        QVERIFY(conf.contains("DNSSEC=yes"));
        QVERIFY(conf.contains("LLMNR=no"));
        QVERIFY(conf.contains("9.9.9.9#dns.quad9.net"));
        d.resolver = "dnsmasq";
        o = RuleGen::dns(d);
        QVERIFY(o.files[0].toMap()["content"].toString().contains("listen-address=127.0.0.1,::1"));
        QVERIFY(o.files[0].toMap()["content"].toString().contains("stop-dns-rebind"));
        d.upstream = "custom";
        d.custom = "9.9.9.9#dns.quad9.net\nserver=evil";
        QVERIFY(!RuleGen::dns(d).error.isEmpty());
        d.custom = "1.2.3.4#bad_host";
        QVERIFY(!RuleGen::dns(d).error.isEmpty());
    }

    void sandboxesGenerate() {
        RuleGen::Sandbox s;
        s.name = "firefox";
        s.exec = "/usr/bin/firefox";
        s.network = true;
        s.audio = true;
        s.writable = {"~/Downloads"};
        auto o = RuleGen::sandbox(s);
        QVERIFY2(o.error.isEmpty(), qPrintable(o.error));
        QCOMPARE(o.files.size(), 4);
        const QString fj = o.files[0].toMap()["content"].toString();
        QVERIFY(fj.contains("whitelist ${HOME}/Downloads"));
        QVERIFY(fj.contains("blacklist ${HOME}/.ssh"));
        QVERIFY(!fj.contains("net none"));
        const QString bw = o.files[1].toMap()["content"].toString();
        QVERIFY(bw.contains("--share-net"));
        QVERIFY(bw.contains("--bind-try \"$HOME/Downloads\" \"$HOME/Downloads\""));
        QVERIFY(bw.contains("/usr/bin/firefox \"$@\""));
        const QString aa = o.files[2].toMap()["content"].toString();
        QVERIFY(aa.contains("profile rektify-firefox /usr/bin/firefox flags=(complain)"));
        QVERIFY(aa.contains("owner @{HOME}/Downloads/** rwk,"));

        s.network = false;
        QVERIFY(RuleGen::sandbox(s).files[0].toMap()["content"].toString().contains("net none"));
        QVERIFY(RuleGen::sandbox(s).files[2].toMap()["content"].toString().contains("deny network inet,"));

        // The AppArmor profile has to parse; check it with the real parser if it's here.
        const QString parser = QStandardPaths::findExecutable("apparmor_parser");
        if (!parser.isEmpty()) {
            QTemporaryDir dir;
            QFile f(dir.filePath("rektify.firefox"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(aa.toUtf8());
            f.close();
            QProcess p;
            p.start(parser, {"-Q", "-K", "--skip-cache", f.fileName()});
            QVERIFY(p.waitForFinished(20000));
            QVERIFY2(p.exitCode() == 0, p.readAllStandardError().constData());
        }

        for (const auto &bad : QStringList{"/usr/bin/fire fox", "/usr/bin/x;id", "relative", "/usr/../bin/sh"}) {
            RuleGen::Sandbox b = s;
            b.exec = bad;
            QVERIFY2(!RuleGen::sandbox(b).error.isEmpty(), qPrintable(bad));
        }
        for (const auto &bad : QStringList{"~/../etc", "~/a b", "/etc;id", "$(id)", "/"}) {
            RuleGen::Sandbox b = s;
            b.writable = {bad};
            QVERIFY2(!RuleGen::sandbox(b).error.isEmpty(), qPrintable(bad));
        }
        RuleGen::Sandbox b = s;
        b.name = "../x";
        QVERIFY(!RuleGen::sandbox(b).error.isEmpty());
    }

    void networkFindings() {
        const auto fw = Net::parseFirewallSections({{"services", fixture("services.txt")}, {"ufw", fixture("ufw-status.txt")},
                                                     {"resolvectl", fixture("resolvectl.txt")}});
        const auto sockets = Net::parseSockets(
            "tcp LISTEN 0 128 0.0.0.0:5432 0.0.0.0:* users:((\"postgres\",pid=10,fd=3))\n"
            "tcp LISTEN 0 128 0.0.0.0:6379 0.0.0.0:* users:((\"redis-server\",pid=11,fd=3))\n"
            "tcp LISTEN 0 128 0.0.0.0:8080 0.0.0.0:* users:((\"docker-proxy\",pid=12,fd=3))\n"
            "tcp LISTEN 0 128 127.0.0.1:631 0.0.0.0:*\n"
            "udp UNCONN 0 0 0.0.0.0:41234 0.0.0.0:*\n"
            "tcp ESTAB 0 0 192.168.1.5:40000 93.184.216.34:21 users:((\"ftp\",pid=13,fd=3))\n");
        const auto items = NetAudit::findings(sockets, true, fw, {{"HTTP", 3}});
        auto find = [&](const QString &key) {
            for (const auto &i : items)
                if (i.key == key)
                    return i;
            return HubItem{};
        };
        QCOMPARE(find("network:listen:tcp:5432").state, QString("open"));        // ufw allows it
        QCOMPARE(find("network:listen:tcp:6379").state, QString("explained"));   // ufw blocks it
        QCOMPARE(find("network:listen:tcp:6379").extra.value("port").toInt(), 6379);
        QVERIFY(find("network:listen:tcp:8080").note.contains("Docker"));        // past the firewall
        QVERIFY(find("network:listen:tcp:631").key.isEmpty());                   // loopback only
        QVERIFY(find("network:listen:udp:41234").key.isEmpty());                 // a client socket
        QCOMPARE(find("network:firewall:open:tcp:5432").severity, QString("high"));
        QVERIFY(!find("network:dns:dnssec").key.isEmpty());
        QVERIFY(!find("network:dns:dot").key.isEmpty());
        QVERIFY(find("network:plain:ftp").evidence.contains("ftp → 93.184.216.34:21"));
        QVERIFY(find("network:plain:capture").summary.contains("3 HTTP"));
        // Without the firewall dump nothing can be judged blocked.
        const auto blind = NetAudit::findings(sockets, true, {}, {});
        for (const auto &i : blind)
            QVERIFY(i.state != "explained");
    }

    void nmapXmlParsesScriptsAndMac() {
        const auto hosts = PortScanner::parseNmapXml(R"(<?xml version="1.0"?><nmaprun><host><status state="up"/>
<address addr="192.168.1.236" addrtype="ipv4"/><address addr="0C:DC:91:EA:0F:74" addrtype="mac" vendor="Amazon Technologies"/>
<ports><port protocol="tcp" portid="1080"><state state="open"/><service name="socks5"/>
<script id="socks-auth-info" output="   No authentication  "/></port></ports>
<hostscript><script id="smb2-security-mode" output="3:1:1: Message signing enabled but not required"/></hostscript>
</host></nmaprun>)");
        QCOMPARE(hosts.size(), 1);
        QCOMPARE(hosts[0].mac, QString("0c:dc:91:ea:0f:74"));
        QCOMPARE(hosts[0].vendor, QString("Amazon Technologies"));
        QCOMPARE(hosts[0].ports.size(), 1);
        QCOMPARE(hosts[0].ports[0].scripts.size(), 1);
        QCOMPARE(hosts[0].ports[0].scripts[0].toMap().value("output").toString(), QString("No authentication"));
        QCOMPARE(hosts[0].scripts.size(), 1);
        QVERIFY(hosts[0].scripts[0].toMap().value("output").toString().contains("not required"));
    }

    void nmapPresetsStayUnprivilegedAndSafe() {
        PortScanner scanner;
        const QVariantList presets = scanner.presets();
        QVERIFY(presets.size() >= 6);
        for (const auto &v : presets) {
            const QString id = v.toMap().value("id").toString();
            QString error;
            const QStringList args = PortScanner::presetArgs(id, true, &error);
            QVERIFY2(!args.isEmpty(), qPrintable(id + ": " + error));
            // TCP connect or ping sweep only: no raw packets, so no root.
            QVERIFY2(args.contains("-sT") || args.contains("-sn"), qPrintable(id));
            for (const QString &bad : {"-sS", "-sU", "-O", "-A", "--privileged"})
                QVERIFY2(!args.contains(bad), qPrintable(id + " uses " + bad));
            const int s = args.indexOf("--script");
            if (s >= 0)
                for (const QString &word : {"intrusive", "brute", "dos", "exploit", "malware"})
                    QVERIFY2(!args[s + 1].contains(word), qPrintable(id + " runs " + word + " scripts"));
        }
        QString error;
        QVERIFY(PortScanner::presetArgs("full", false, &error).isEmpty());
        QVERIFY(error.contains("one address"));
        QVERIFY(PortScanner::presetArgs("rm -rf", true, &error).isEmpty());
        QVERIFY(PortScanner::presetArgs("quick", true, &error).contains("-Pn"));
        QVERIFY(!PortScanner::presetArgs("discover", true, &error).contains("-Pn"));
    }

    void nmapPresetScriptsAreSafe() {
        // Every script a preset names is in nmap's "safe" category, checked
        // against the installed script.db rather than a list kept here.
        PortScanner scanner;
        QStringList ids;
        for (const auto &v : scanner.presets()) {
            const QVariantMap p = v.toMap();
            ids << p.value("id").toString();
            QVERIFY2(!p.value("group").toString().isEmpty(), qPrintable(p.value("id").toString() + " has no group"));
        }
        for (const char *id : {"router", "web", "files", "remote", "iot", "databases", "mail"})
            QVERIFY2(ids.contains(id), id);
        QString error;
        const QStringList tls = PortScanner::presetArgs("tls", true, &error);
        QVERIFY(tls.join(' ').contains("ssl-dh-params") && tls.join(' ').contains("ssl-known-key"));
        QVERIFY(PortScanner::isTarget("gateway"));
        QFile db("/usr/share/nmap/scripts/script.db");
        if (!db.open(QIODevice::ReadOnly))
            QSKIP("nmap isn't installed");
        // "version" scripts only run with -sV and send nothing beyond it.
        // ssl-enum-ciphers is nmap's "intrusive" only because it makes many
        // TLS handshakes; it is the one way to find weak ciphers, and the
        // TLS preset says so.
        const QSet<QString> exceptions{"ssl-enum-ciphers"};
        QHash<QString, bool> safe;
        static const QRegularExpression entry("filename = \"([^\"]+)\\.nse\", categories = \\{([^}]*)\\}");
        for (auto it = entry.globalMatch(QString::fromUtf8(db.readAll())); it.hasNext();) {
            const auto m = it.next();
            safe.insert(m.captured(1), m.captured(2).contains("\"safe\"") || m.captured(2).trimmed() == "\"version\",");
        }
        QVERIFY(safe.size() > 400);
        for (const QString &id : ids) {
            const QStringList args = PortScanner::presetArgs(id, true, &error);
            const int s = args.indexOf("--script");
            if (s < 0 || args[s + 1] == "vuln and safe")
                continue;
            for (const QString &script : args[s + 1].split(',')) {
                QVERIFY2(safe.contains(script), qPrintable(id + ": no script " + script));
                QVERIFY2(safe.value(script) || exceptions.contains(script), qPrintable(id + ": " + script + " isn't in the safe category"));
            }
        }
    }

    void nmapPresetRefusesPublicTargets() {
        PortScanner scanner;
        if (!scanner.nmapInstalled())
            QSKIP("nmap isn't installed");
        scanner.runPreset("quick", "8.8.8.8");
        QVERIFY(!scanner.running());
        QVERIFY(!scanner.error().isEmpty());
    }

    void newDeviceWatchComparesWithBaseline() {
        const QVariantMap baseline{{"recordedAt", "2026-12-01T10:00:00"},
                                   {"devices", QVariantList{QVariantMap{{"address", "192.168.1.1"}}, QVariantMap{{"address", "192.168.1.9"}}}}};
        PortScanner::Host a, b;
        a.address = "192.168.1.1";
        b.address = "192.168.1.50";
        b.vendor = "Espressif";
        const QVariantMap w = PortScanner::compareWatch(baseline, {a, b});
        QVERIFY(w.value("recorded").toBool());
        QCOMPARE(w.value("added").toList().size(), 1);
        QCOMPARE(w.value("added").toList()[0].toMap().value("address").toString(), QString("192.168.1.50"));
        QCOMPARE(w.value("gone").toList().size(), 1);
        QCOMPARE(w.value("gone").toList()[0].toMap().value("address").toString(), QString("192.168.1.9"));
        QVERIFY(!PortScanner::compareWatch({}, {a}).value("recorded").toBool());
    }

    void reportParsersReadTheirTools() {
        QCOMPARE(SecurityReport::portRanges({55443, 1080, 4070, 5541, 55442, 55444, 55445, 4070}),
                 QString("1080, 4070, 5541, 55442–55445"));
        QCOMPARE(SecurityReport::portRanges({80, 81}), QString("80, 81"));
        const QHash<QString, QString> table{{"0CDC91", "Amazon Technologies"}, {"0C7955", "Hui Zhou Gaoshengda"}, {"70B3D5ABC", "Tiny Co"}};
        QCOMPARE(SecurityReport::vendorFor("0c:dc:91:ea:0f:74", table), QString("Amazon Technologies"));
        QCOMPARE(SecurityReport::vendorFor("70:b3:d5:ab:c1:23", table), QString("Tiny Co"));
        QVERIFY(SecurityReport::vendorFor("da:00:11:22:33:44", table).contains("randomised"));
        QCOMPARE(SecurityReport::vendorFor("00:11:22:33:44:55", table), QString());
        const auto neigh = SecurityReport::parseNeigh(R"([{"dst":"192.168.1.254","dev":"wlan0","lladdr":"68:AB:A9:33:61:61","state":["REACHABLE"]},
            {"dst":"fe80::1","lladdr":"68:ab:a9:33:61:61"},{"dst":"192.168.1.7","state":["FAILED"]},
            {"dst":"192.168.1.8","lladdr":"00:00:00:00:00:08","state":["FAILED"]}])");
        QCOMPARE(neigh.size(), 1);
        QCOMPARE(neigh.value("192.168.1.254"), QString("68:ab:a9:33:61:61"));
        const auto wifi = SecurityReport::parseNmcliWifi("no:Neighbour:WPA2\nyes:Home\\:Net:WPA2 WPA3\n");
        QCOMPARE(wifi.first, QString("Home:Net"));
        QCOMPARE(wifi.second, QString("WPA2 WPA3"));
    }

    void reportAnalyzesAHomeNetwork() {
        using D = SecurityReport::Device;
        auto port = [](int n, const QString &label = {}, const QVariantList &scripts = {}, const QString &product = {}) {
            PortScanner::Port p;
            p.port = n;
            p.label = label.isEmpty() ? QString("port %1").arg(n) : label;
            p.scripts = scripts;
            p.product = product;
            return p;
        };
        auto script = [](const QString &id, const QString &out) { return QVariantList{QVariantMap{{"id", id}, {"output", out}}}; };

        SecurityReport::Facts f;
        f.date = "2026-12-10";
        f.hostname = "oma";
        f.selfAddress = "192.168.1.129";
        f.subnet = "192.168.1.0/24";
        f.gateway = "192.168.1.254";
        f.servicesScanned = true;
        D router;
        router.address = "192.168.1.254";
        router.gateway = true;
        router.vendor = "Sagemcom";
        router.ports = {port(53, "DNS"), port(80, "HTTP", script("http-server-header", "lighttpd/1.4.54")),
                        port(443, "HTTPS", script("ssl-cert", "Subject: commonName=gw\nIssuer: commonName=gw\n"))};
        D self;
        self.address = "192.168.1.129";
        self.self = true;
        D echo;
        echo.address = "192.168.1.236";
        echo.mac = "0c:dc:91:ea:0f:74";
        echo.vendor = "Amazon Technologies";
        echo.ports = {port(1080, "SOCKS", script("socks-auth-info", "No authentication")), port(4070), port(5541),
                      port(55442), port(55443), port(55444), port(55445)};
        D tv;
        tv.address = "192.168.1.160";
        tv.vendor = "Samsung Electronics";
        for (int n : {4000, 7000, 7443, 8001, 8002, 8008, 8009, 9080})
            tv.ports << port(n);
        tv.ports << port(8080, "HTTP", script("http-cors", "GET POST PUT"));
        D pc;
        pc.address = "192.168.1.194";
        pc.name = "DPV-7XP6PL3";
        pc.vendor = "Intel Corporate";
        pc.ports = {port(135), port(139), port(445), port(5357)};
        pc.scripts = script("smb2-security-mode", "3:1:1: Message signing enabled but not required");
        D phone;
        phone.address = "192.168.1.164";
        phone.vendor = "Apple";
        phone.ports = {port(62078)};
        D ring;
        ring.address = "192.168.1.95";
        ring.vendor = "Ring";
        D odd;
        odd.address = "192.168.1.127";
        odd.mac = "0c:79:55:ea:01:a2";
        odd.vendor = "Hui Zhou Gaoshengda Technology";
        f.devices = {router, self, echo, tv, pc, phone, ring, odd};
        f.publicIpv6 = {"2600:1700:abcd::12"};
        f.firewallKnown = true;
        f.firewallActive = true;
        f.firewallManager = "ufw";
        f.firewallDefaultIn = "deny";
        f.socketsKnown = true;
        f.llmnr = true;
        f.mdns = true;
        f.dockerChecked = true;
        f.dockerPublished = 3;
        f.wifiSsid = "Home";
        f.wifiSecurity = "WPA2 WPA3";

        const QVariantMap r = SecurityReport::analyze(f);
        if (qEnvironmentVariableIsSet("REKTIFY_REPORT_FIXTURE")) {
            QFile out(qEnvironmentVariable("REKTIFY_REPORT_FIXTURE"));
            QVERIFY(out.open(QIODevice::WriteOnly));
            QVariantMap withTime = r;
            withTime["generatedAt"] = "2026-12-10T21:14:00";
            out.write(QJsonDocument(QJsonObject::fromVariantMap(withTime)).toJson());
        }
        QCOMPARE(r.value("posture").toString(), QString("Moderate"));
        QCOMPARE(r.value("deviceCount").toInt(), 8);
        QCOMPARE(r.value("high").toInt(), 2);
        QCOMPARE(r.value("medium").toInt(), 3);
        QCOMPARE(r.value("low").toInt(), 4);
        const QVariantList findings = r.value("findings").toList();
        QStringList titles;
        for (const auto &v : findings)
            titles << v.toMap().value("id").toString() + " " + v.toMap().value("severity").toString() + " " + v.toMap().value("title").toString();
        QVERIFY2(titles[0].contains("high Unauthenticated SOCKS proxy"), qPrintable(titles.join('\n')));
        QVERIFY2(titles[1].contains("high Flat network"), qPrintable(titles.join('\n')));
        const QString all = titles.join('\n');
        QVERIFY2(all.contains("medium Windows file sharing"), qPrintable(all));
        QVERIFY2(all.contains("medium Smart TV exposes 9 services, one open to any web page"), qPrintable(all));
        QVERIFY2(all.contains("medium Router admin page runs lighttpd/1.4.54, plain HTTP, self-signed TLS"), qPrintable(all));
        QVERIFY2(all.contains("lowmed Wi-Fi allows WPA2 fallback"), qPrintable(all));
        QVERIFY2(all.contains("low Unidentified device (Hui Zhou Gaoshengda Technology chip)"), qPrintable(all));
        QVERIFY2(all.contains("public IPv6"), qPrintable(all));
        QVERIFY2(all.contains("LLMNR and mDNS"), qPrintable(all));

        QStringList good;
        for (const auto &v : r.value("good").toList())
            good << v.toMap().value("label").toString();
        QVERIFY2(good.contains("Router") && good.contains("Docker") && good.contains("Firewall") && good.contains("This computer"),
                 qPrintable(good.join(", ")));
        QVERIFY2(good.contains("iPhone / iPad and Ring doorbell / camera"), qPrintable(good.join(", ")));

        // The plan: the proxy and the router today, separating devices is the biggest win.
        const QVariantList plan = r.value("plan").toList();
        QCOMPARE(plan.size(), 3);
        QStringList today;
        for (const auto &s : plan[0].toMap().value("steps").toList())
            today << s.toMap().value("key").toString();
        QVERIFY2(today.contains("proxy-192.168.1.236") && today.contains("router") && today.contains("unknown"), qPrintable(today.join(", ")));
        bool biggest = false;
        for (const auto &s : plan[1].toMap().value("steps").toList())
            if (s.toMap().value("key") == "segment")
                biggest = s.toMap().value("biggest").toBool();
        QVERIFY(biggest);

        // The inventory: the router first, the proxy port highlighted, short addresses.
        const QVariantList devices = r.value("devices").toList();
        QCOMPARE(devices[0].toMap().value("short").toString(), QString(".254"));
        QCOMPARE(devices[1].toMap().value("ports").toString(), QString("none (UDP 5355, UDP 5353)"));
        bool hot = false;
        for (const auto &v : devices)
            if (v.toMap().value("short") == ".236")
                hot = v.toMap().value("hot").toList().contains(1080)
                      && v.toMap().value("ports").toString() == "1080, 4070, 5541, 55442–55445";
        QVERIFY(hot);
    }

    void reportCountsChecklistItemsAndEscapesHtml() {
        SecurityReport::Facts f;
        f.date = "2026-12-10";
        f.hostname = "oma";
        f.subnet = "192.168.1.0/24";
        SecurityReport::Device evil;
        evil.address = "192.168.1.66";
        evil.name = "<img src=x onerror=alert(1)>";
        evil.ports << PortScanner::Port{};
        evil.ports[0].port = 23;
        evil.ports[0].label = "Telnet";
        f.devices << evil;
        for (int i = 0; i < 9; ++i) {
            HubItem h;
            h.key = QString("hardening:X%1").arg(i);
            h.title = QString("Check %1 fails").arg(i);
            h.severity = i == 0 ? "critical" : "medium";
            h.category = "Kernel";
            h.action = i == 0 ? "fix" : "none";
            f.system << h;
        }
        const QVariantMap r = SecurityReport::analyze(f);
        QCOMPARE(r.value("posture").toString(), QString("Critical"));
        // Six checklist items on their own, the rest in one entry.
        int fromChecklist = 0;
        for (const auto &v : r.value("findings").toList())
            fromChecklist += v.toMap().value("checklist").toBool();
        QCOMPARE(fromChecklist, 7);
        const QString html = SecurityReport::html(r);
        QVERIFY(html.contains("Telnet is open"));
        QVERIFY(!html.contains("<img src=x"));
        QVERIFY(html.contains("&lt;img src=x"));
    }

    void reportKeepsItselfPrivateAndExports() {
        QTemporaryDir dir;
        const QString state = dir.path() + "/state/report.json";
        QDir().mkpath(dir.path() + "/state");
        QVariantMap r = SecurityReport::analyze(SecurityReport::Facts{});
        r["date"] = "2026-12-10";
        {
            QFile f(state);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(QJsonObject::fromVariantMap(r)).toJson());
        }
        // A saved report comes back on the next start.
        FakePicker picker;
        SecurityReport report(nullptr, nullptr, nullptr, nullptr, &picker, state);
        QVERIFY(report.hasReport());
        QCOMPARE(report.report().value("date").toString(), QString("2026-12-10"));

        const QString fixture = qEnvironmentVariable("REKTIFY_REPORT_FIXTURE");
        if (!fixture.isEmpty()) {
            QFile in(fixture);
            if (in.open(QIODevice::ReadOnly)) {
                QFile out(state);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(in.readAll());
            }
        }
        SecurityReport again(nullptr, nullptr, nullptr, nullptr, &picker, state);
        const QString outDir = fixture.isEmpty() ? dir.path() : QFileInfo(fixture).absolutePath();
        picker.path = outDir + "/report.pdf";
        again.exportPdf();
        QFile pdf(picker.path);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QVERIFY(pdf.read(5) == "%PDF-");
        // It describes your network: yours only.
        QCOMPARE(QFileInfo(picker.path).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions{});
        picker.path = outDir + "/report.html";
        again.exportHtml();
        QFile html(picker.path);
        QVERIFY(html.open(QIODevice::ReadOnly));
        QVERIFY(html.readAll().contains("Step-by-step hardening plan"));
        QCOMPARE(QFileInfo(picker.path).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions{});
        QVERIFY(again.error().isEmpty());
    }

    void nmapXmlParses() {
        const auto hosts = PortScanner::parseNmapXml(R"(<?xml version="1.0"?><nmaprun><host><status state="up"/>
            <address addr="192.168.1.20" addrtype="ipv4"/><address addr="AA:BB:CC:DD:EE:FF" addrtype="mac"/>
            <hostnames><hostname name="printer.lan" type="PTR"/></hostnames><ports>
            <port protocol="tcp" portid="23"><state state="open"/><service name="telnet" product="BusyBox telnetd"/></port>
            <port protocol="tcp" portid="80"><state state="closed"/><service name="http"/></port>
            </ports></host></nmaprun>)");
        QCOMPARE(hosts.size(), 1);
        QCOMPARE(hosts[0].address, QString("192.168.1.20"));
        QCOMPARE(hosts[0].name, QString("printer.lan"));
        QCOMPARE(hosts[0].ports.size(), 1);
        QCOMPARE(hosts[0].ports[0].label, QString("Telnet"));
        QCOMPARE(hosts[0].ports[0].product, QString("BusyBox telnetd"));
        QCOMPARE(hosts[0].ports[0].exposure, QString("critical"));
    }

    void portScannerFindsALocalListener() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        PortScanner scanner;
        QSignalSpy done(&scanner, &PortScanner::findingsChanged);
        scanner.scan("127.0.0.1", QString::number(server.serverPort()) + "," + QString::number(server.serverPort() + 1));
        QVERIFY(done.wait(5000));
        QCOMPARE(scanner.hosts().size(), 1);
        const auto ports = scanner.hosts()[0].toMap()["ports"].toList();
        QCOMPARE(ports.size(), 1);
        QCOMPARE(ports[0].toMap()["port"].toInt(), int(server.serverPort()));
        // Public addresses are refused before anything is sent.
        scanner.scan("1.1.1.1", "80");
        QVERIFY(!scanner.error().isEmpty());
        QVERIFY(!scanner.running());
    }

    void isolationListsAppsAndInstallsOnlyInHome() {
        QTemporaryDir apps;
        writeFile(apps.filePath("viewer.desktop"),
                  "[Desktop Entry]\nType=Application\nName=Viewer, the app\nExec=env FOO=1 sh %U\nCategories=Office;\n");
        writeFile(apps.filePath("hidden.desktop"), "[Desktop Entry]\nType=Application\nName=Hidden\nExec=sh\nNoDisplay=true\n");
        Isolation iso({apps.path()});
        QCOMPARE(iso.apps().size(), 1);
        QCOMPARE(iso.apps()[0].toMap()["name"].toString(), QString("Viewer, the app"));
        QVERIFY(iso.apps()[0].toMap()["exec"].toString().endsWith("sh"));
        QVERIFY(!iso.install("/etc/apparmor.d/x", "x").isEmpty());
        QVERIFY(!iso.install("~/.config/firejail/../../.bashrc", "x").isEmpty());
        QVERIFY(!iso.install("~/.bashrc", "x").isEmpty());
    }

    void checklistMergesSources() {
        auto make = [](const QString &id, const QString &severity, bool fix) {
            Check c;
            c.id = id;
            c.title = "Title " + id;
            c.severity = severity;
            c.category = "Cat";
            c.hasFix = fix;
            return c;
        };
        FindingsModel model;
        model.setChecks({make("SSH-OPTIONS", "medium", true), make("STRG-FILESYSTEMS", "low", true),
                         make("PKGS-UPDATES", "medium", true), make("LOGG-AUDIT-RULES", "low", true)});
        model.setResult({"SSH-OPTIONS", 1, "[FAIL] X11Forwarding yes", false});
        model.setResult({"STRG-FILESYSTEMS", 0, {}, false});
        model.setResult({"PKGS-UPDATES", 0, {}, false});
        // LOGG-AUDIT-RULES not checked yet (pending).

        auto sca = [](int id, const QString &title) {
            ScaFinding f;
            f.policyId = "p";
            f.id = id;
            f.title = title;
            f.remediation = "do it";
            return f;
        };
        ChecklistInputs in;
        in.checks = &model;
        in.sca = {sca(1, "CIS 5.2.4 - Ensure SSH X11 forwarding is disabled"), sca(2, "Ensure cramfs is disabled."),
                  sca(3, "Ensure hosts.deny"), sca(4, "Unmapped thing"), sca(5, "Audit logins")};
        in.scaMap = {{"p:1", {{"SSH-OPTIONS"}, "dropin", "drop-in note"}},
                     {"p:2", {{"STRG-FILESYSTEMS"}, "equivalent", "same thing"}},
                     {"p:3", {{}, "na", "tcp wrappers are gone"}},
                     {"p:5", {{"LOGG-AUDIT-RULES"}, "fixes", ""}}};
        Advisory fixed;
        fixed.name = "AVG-1"; fixed.packages = {"pam"}; fixed.issues = {"CVE-1"}; fixed.severity = "High"; fixed.fixed = "2-1";
        Advisory waiting;
        waiting.name = "AVG-2"; waiting.packages = {"libxml2"}; waiting.issues = {"CVE-2", "CVE-3"}; waiting.severity = "Low";
        in.advisories = {fixed, waiting};
        FimFile changed{"/usr/bin/sudo", "new", "today", "", "rwsr-xr-x", "root", 2};
        FimFile accepted{"/etc/hosts", "ok", "today", "", "rw-r--r--", "root", 3};
        in.changedFiles = {changed, accepted};
        in.accepted = {{"/etc/hosts", "ok"}};
        in.reviewed = {{"cve:AVG-2", "1 Jan"}};

        const auto items = Checklist::build(in);
        auto find = [&](const QString &key) -> const HubItem * {
            for (const auto &i : items)
                if (i.key == key)
                    return &i;
            return nullptr;
        };

        // The Wazuh X11 failure joins REKTify's failing SSH check instead of being listed twice.
        const HubItem *ssh = find("hardening:SSH-OPTIONS");
        QVERIFY(ssh);
        QCOMPARE(ssh->action, QString("fix"));
        QCOMPARE(ssh->related.size(), 1);
        QVERIFY(!find("wazuh:p:1"));
        QVERIFY(ssh->related[0].toMap()["title"].toString().contains("Ensure SSH X11 forwarding is disabled"));

        // REKTify passes the equivalent check, so Wazuh's failure is explained.
        QCOMPARE(find("wazuh:p:2")->state, QString("explained"));
        QVERIFY(find("wazuh:p:2")->note.contains("passes"));
        QCOMPARE(find("wazuh:p:3")->state, QString("explained"));
        // Unmapped: open, Wazuh's own remediation, nothing to click.
        QCOMPARE(find("wazuh:p:4")->state, QString("open"));
        QCOMPARE(find("wazuh:p:4")->action, QString("none"));
        QCOMPARE(find("wazuh:p:4")->remediation, QStringList{"do it"});
        // Not audited yet, but REKTify's fix resolves it.
        QCOMPARE(find("wazuh:p:5")->action, QString("fix"));
        QCOMPARE(find("wazuh:p:5")->fixIds, QStringList{"LOGG-AUDIT-RULES"});

        QCOMPARE(find("cve:AVG-1")->fixIds, QStringList{"PKGS-UPDATES"});
        QCOMPARE(find("cve:AVG-1")->severity, QString("high"));
        QCOMPARE(find("cve:AVG-2")->action, QString("none"));
        QCOMPARE(find("cve:AVG-2")->state, QString("reviewed"));

        QCOMPARE(find("fim:/usr/bin/sudo")->action, QString("restore"));
        QCOMPARE(find("fim:/usr/bin/sudo")->severity, QString("high"));
        QVERIFY(!find("fim:/etc/hosts"));  // accepted at this exact hash

        // Open before reviewed before explained.
        for (int i = 1; i < items.size(); ++i)
            QVERIFY(Checklist::stateRank(items[i - 1].state) <= Checklist::stateRank(items[i].state));

        ChecklistModel list;
        list.setItems(items);
        list.setFilter("fixable");
        for (int r = 0; r < list.rowCount(); ++r)
            QVERIFY(list.data(list.index(r), ChecklistModel::ActionRole).toString() != "none");
        list.setFilter("open");
        list.setSource("cve");
        QCOMPARE(list.rowCount(), 1);
        QCOMPARE(list.keyAt(0), QString("cve:AVG-1"));
    }

    void hubPlansOneFixPerCheckAndKeepsState() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "PKGS-UPDATES", "medium", true);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        writeFile(dir.path() + "/pkexec", "#!/bin/sh\nexec \"$@\"\n", true);
        writeFile(dir.path() + "/arch-audit", R"(#!/bin/sh
echo '[{"name":"AVG-1","packages":["pam"],"status":"Vulnerable","type":"x","severity":"High","fixed":"2-1","issues":["CVE-1"]},
{"name":"AVG-2","packages":["zlib"],"status":"Vulnerable","type":"y","severity":"Low","fixed":"3-1","issues":["CVE-2"]}]'
)", true);
        Backend backend(dir.path() + "/helper", dir.path() + "/checks", nullptr, dir.path() + "/pkexec");
        const QString state = dir.path() + "/state/hub.json";
        {
            Hub hub(&backend, dir.path() + "/no-wazuh.json", state, dir.path() + "/arch-audit",
                    new RektifyClient(dir.path() + "/no-rektify"));
            hub.refresh();
            QTRY_COMPARE(hub.cves()->advisories().size(), 2);
            const auto plan = hub.plan();
            QCOMPARE(plan.size(), 1);  // two CVEs, one upgrade
            QCOMPARE(plan[0].toMap()["id"].toString(), QString("PKGS-UPDATES"));
            QCOMPARE(plan[0].toMap()["findings"].toStringList().size(), 2);
            QCOMPARE(plan[0].toMap()["severity"].toString(), QString("high"));

            const auto sources = hub.sources();
            QCOMPARE(sources[1].toMap()["state"].toString(), QString("off"));  // Wazuh not set up
            QVERIFY(sources[1].toMap()["detail"].toString().contains("omacraft-wazuh"));
            QCOMPARE(sources.last().toMap()["state"].toString(), QString("off"));  // REKTify missing

            hub.markReviewed("cve:AVG-2");
            QCOMPARE(hub.details("cve:AVG-2")["state"].toString(), QString("reviewed"));
            QCOMPARE(hub.plan()[0].toMap()["findings"].toStringList().size(), 1);
            QVERIFY(hub.reportMarkdown().contains("Reviewed and kept"));
        }
        // What you reviewed survives a restart, and only you can read it.
        QCOMPARE(QFileInfo(state).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
        Hub again(&backend, dir.path() + "/no-wazuh.json", state, dir.path() + "/arch-audit",
                  new RektifyClient(dir.path() + "/no-rektify"));
        again.refresh();
        QTRY_COMPARE(again.cves()->advisories().size(), 2);
        QCOMPARE(again.details("cve:AVG-2")["state"].toString(), QString("reviewed"));
    }

    void backendRestoresFiles() {
        QTemporaryDir dir;
        addCheck(dir.path() + "/checks", "A-PASS", "low", false);
        writeFile(dir.path() + "/helper", kFakeHelper, true);
        writeFile(dir.path() + "/pkexec", "#!/bin/sh\nexec \"$@\"\n", true);
        Backend backend(dir.path() + "/helper", dir.path() + "/checks", nullptr, dir.path() + "/pkexec");

        QSignalSpy restored(&backend, &Backend::fileRestored);
        QSignalSpy done(&backend, &Backend::operationFinished);
        backend.restoreFiles({"/usr/bin/sudo", "/opt/thing", "relative", "/usr/../etc/x"});
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0][0].toString(), QString("restore"));
        QVERIFY(!done[0][1].toBool());  // /opt/thing has no owning package in the fake
        QCOMPARE(restored.count(), 2);  // the two junk paths never reach the helper
        QCOMPARE(restored[0][0].toString(), QString("/usr/bin/sudo"));
        QCOMPARE(restored[0][1].toInt(), 0);
        QVERIFY(backend.log().contains("reinstalling the owner of /usr/bin/sudo"));
        QTRY_VERIFY(!backend.busy());
    }
};

int runRektifyTests(int argc, char **argv)
{
    REKTifyTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "rektify_suite_tests.moc"
