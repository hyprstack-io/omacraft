// REKTify's network monitoring: Suricata's alerts, the built-in sentinel's
// detectors, the alert gate, the watcher end to end, and the IDS page's
// answers when Suricata isn't there.

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "rektify/rk_backend.h"
#include "rektify/rk_ids.h"
#include "rektify/rk_privacy.h"
#include "rektify/rk_netdiag.h"
#include "rektify/rk_isolation.h"
#include "rektify/rk_idsengine.h"

using namespace IdsEngine;

namespace {

void put(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(bytes);
}

const QDateTime t0 = QDateTime(QDate(2026, 12, 16), QTime(12, 0), QTimeZone::UTC);

const char *kArpHeader = "IP address       HW type     Flags       HW address            Mask     Device\n";

}  // namespace

class RektifyIdsTests : public QObject {
    Q_OBJECT

private slots:
    void eveAlertParses() {
        const QByteArray line = R"({"timestamp":"2026-12-16T12:00:01.123456+0000","event_type":"alert","src_ip":"192.168.1.66","src_port":51515,"dest_ip":"192.168.1.10","dest_port":22,"proto":"TCP","alert":{"action":"allowed","signature_id":2001219,"signature":"ET SCAN Potential SSH Scan","category":"Attempted Information Leak","severity":2}})";
        const auto a = parseEve(line);
        QVERIFY(a.has_value());
        QCOMPARE(a->severity, QString("high"));
        QCOMPARE(a->engine, QString("suricata"));
        QCOMPARE(a->title, QString("ET SCAN Potential SSH Scan"));
        QCOMPARE(a->src, QString("192.168.1.66:51515"));
        QCOMPARE(a->dst, QString("192.168.1.10:22"));
        QVERIFY(a->detail.contains("Attempted Information Leak"));
        QCOMPARE(a->key, QString("suricata:2001219:192.168.1.66"));
        // Severity 1 is critical; other event types and junk are ignored.
        QCOMPARE(parseEve(QByteArray(line).replace("\"severity\":2", "\"severity\":1"))->severity, QString("critical"));
        QVERIFY(!parseEve(R"({"event_type":"flow"})").has_value());
        QVERIFY(!parseEve("not json").has_value());
    }

    void gatewayFromProcRoute() {
        const QString route = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
                              "wlp58s0\t00000000\t0101A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n"
                              "wlp58s0\t0001A8C0\t00000000\t0001\t0\t0\t600\t00FFFFFF\t0\t0\t0\n";
        QCOMPARE(defaultGateway(route), QString("192.168.1.1"));
        QCOMPARE(defaultGateway("Iface\tDestination\n"), QString());
    }

    void arpSpoofingRaisesCritical() {
        const QString before = QString(kArpHeader) +
            "192.168.1.1      0x1         0x2         aa:bb:cc:00:00:01     *        wlp58s0\n"
            "192.168.1.20     0x1         0x2         aa:bb:cc:00:00:20     *        wlp58s0\n"
            "192.168.1.99     0x1         0x0         00:00:00:00:00:00     *        wlp58s0\n";
        const auto prev = parseArp(before);
        QCOMPARE(prev.size(), 2);  // incomplete entries are skipped
        QCOMPARE(prev[0].mac, QString("aa:bb:cc:00:00:01"));

        // The router's address now answers with the laptop at .66's card.
        const QString after = QString(kArpHeader) +
            "192.168.1.1      0x1         0x2         de:ad:be:ef:00:66     *        wlp58s0\n"
            "192.168.1.20     0x1         0x2         aa:bb:cc:00:00:20     *        wlp58s0\n"
            "192.168.1.66     0x1         0x2         de:ad:be:ef:00:66     *        wlp58s0\n";
        QSet<QString> known{"aa:bb:cc:00:00:01", "aa:bb:cc:00:00:20"};
        const auto alerts = arpAlerts(prev, parseArp(after), "192.168.1.1", &known, t0);
        QVERIFY(std::any_of(alerts.begin(), alerts.end(), [](const Alert &a) {
            return a.severity == "critical" && a.title.contains("router") && a.detail.contains("192.168.1.66");
        }));
        // A device never seen before is noted, at low severity, and remembered.
        QVERIFY(std::any_of(alerts.begin(), alerts.end(), [](const Alert &a) { return a.severity == "low"; }));
        QVERIFY(known.contains("de:ad:be:ef:00:66"));
        // Nothing changed: nothing to say.
        QVERIFY(arpAlerts(prev, prev, "192.168.1.1", &known, t0).isEmpty());
    }

    void newListenerRaisesAlert() {
        const QString header = "  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode\n";
        const QString before = header +
            "   0: 0100007F:0277 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 1 1\n";
        // 0.0.0.0:4444 listening, and an established connection (01) that isn't a listener.
        const QString after = before +
            "   1: 00000000:115C 00000000:0000 0A 00000000:00000000 00:00000000 00000000  1000        0 2 1\n"
            "   2: 0A01A8C0:D2F0 5DB8D822:01BB 01 00000000:00000000 00:00000000 00000000  1000        0 3 1\n";
        const auto prev = parseProcNet(before, "tcp");
        const auto cur = parseProcNet(after, "tcp");
        QCOMPARE(prev.size(), 1);
        QVERIFY(prev[0].loopback);
        QCOMPARE(cur.size(), 2);
        const auto alerts = listenerAlerts(prev, cur, t0);
        QCOMPARE(alerts.size(), 1);
        QCOMPARE(alerts[0].severity, QString("medium"));
        QVERIFY(alerts[0].title.contains("4444"));
        // A new loopback-only listener isn't reachable from the network.
        const QString loop = before + "   1: 0100007F:1F90 00000000:0000 0A 00000000:00000000 00:00000000 00000000 1000 0 4 1\n";
        QVERIFY(listenerAlerts(prev, parseProcNet(loop, "tcp"), t0).isEmpty());
        // IPv6 any-address.
        const QString v6 = header + "   0: 00000000000000000000000000000000:0016 00000000000000000000000000000000:0000 0A 0 0 0 0 0 1 1\n";
        const auto l6 = parseProcNet(v6, "tcp6");
        QCOMPARE(l6.size(), 1);
        QCOMPARE(l6[0].port, 22);
        QVERIFY(!l6[0].loopback);
    }

    void portScanDetected() {
        const auto drop = parseKernelDrop("[UFW BLOCK] IN=wlp58s0 OUT= MAC=f4:26 SRC=192.168.1.66 DST=192.168.1.10 LEN=44 TOS=0x00 "
                                          "PREC=0x00 TTL=52 ID=1 PROTO=TCP SPT=40000 DPT=23 WINDOW=1024 RES=0x00 SYN URGP=0");
        QVERIFY(drop.has_value());
        QCOMPARE(drop->src, QString("192.168.1.66"));
        QCOMPARE(drop->dport, 23);
        QVERIFY(!parseKernelDrop("wlp58s0: link becomes ready").has_value());
        // Outbound drops (no IN=) aren't someone probing us.
        QVERIFY(!parseKernelDrop("[UFW BLOCK] IN= OUT=wlp58s0 SRC=192.168.1.10 DST=1.1.1.1 PROTO=TCP SPT=1 DPT=25").has_value());

        ScanDetector scans;
        std::optional<Alert> alert;
        for (int port = 1; port <= 14; ++port) {
            FwDrop d = *drop;
            d.dport = port;
            alert = scans.add(d, t0.addSecs(port));
        }
        QVERIFY(!alert.has_value());  // 14 ports: not yet
        FwDrop d = *drop;
        d.dport = 15;
        alert = scans.add(d, t0.addSecs(20));
        QVERIFY(alert.has_value());
        QCOMPARE(alert->severity, QString("high"));
        QVERIFY(alert->title.contains("192.168.1.66"));
        // Reported once, not on every further port.
        d.dport = 16;
        QVERIFY(!scans.add(d, t0.addSecs(21)).has_value());
        // Ports spread over more than a minute aren't a scan.
        ScanDetector slow;
        std::optional<Alert> none;
        for (int port = 1; port <= 20; ++port) {
            FwDrop s = *drop;
            s.dport = port;
            none = slow.add(s, t0.addSecs(port * 10));
        }
        QVERIFY(!none.has_value());
    }

    void alertGateDedupesAndRateLimits() {
        AlertGate gate;
        Alert a;
        a.severity = "high";
        a.key = "scan:1";
        QVERIFY(gate.allow(a, t0));
        QVERIFY(!gate.allow(a, t0.addSecs(60)));       // same thing within 10 minutes
        QVERIFY(gate.allow(a, t0.addSecs(11 * 60)));   // and again after
        // At most six a minute, then the rest are counted for a summary.
        AlertGate flood;
        int allowed = 0;
        for (int i = 0; i < 40; ++i) {
            Alert b;
            b.severity = "critical";
            b.key = "eve:" + QString::number(i);
            allowed += flood.allow(b, t0.addSecs(i)) ? 1 : 0;
        }
        QCOMPARE(allowed, 6);
        QCOMPARE(flood.takeSuppressed(), 34);
        QCOMPARE(flood.takeSuppressed(), 0);
        QVERIFY(severityRank("critical") > severityRank("high"));
        QVERIFY(severityRank("high") > severityRank("medium"));
        QVERIFY(severityRank("medium") > severityRank("low"));
    }

    void detectorsForgetOldSources() {
        // Drops from thousands of (spoofed) addresses mustn't grow memory forever.
        ScanDetector scans;
        AlertGate gate;
        for (int i = 0; i < 5000; ++i) {
            FwDrop d;
            d.src = QString("10.%1.%2.1").arg(i / 250).arg(i % 250);
            d.dport = 22;
            scans.add(d, t0.addSecs(i));
            Alert a;
            a.key = "k" + QString::number(i);
            gate.allow(a, t0.addSecs(i * 60));
        }
        QVERIFY2(scans.tracked() < 200, qPrintable(QString::number(scans.tracked())));
        QVERIFY2(gate.tracked() < 200, qPrintable(QString::number(gate.tracked())));
    }

    void watcherLogsAndNotifies() {
        QTemporaryDir dir;
        Paths p = Paths::under(dir.path());
        put(p.arp, kArpHeader);
        put(p.route, "Iface\tDestination\tGateway\n");
        put(p.tcp, "  sl  local_address\n");
        put(p.tcp6, "  sl  local_address\n");
        put(p.eve, "");
        QList<Alert> notified;
        Watch watch(p, [&](const Alert &a) { notified << a; });
        watch.setUseKernelLog(false);
        watch.tick(t0);
        // Suricata writes an alert after the watcher started.
        QFile eve(p.eve);
        QVERIFY(eve.open(QIODevice::Append));
        eve.write(R"({"event_type":"alert","src_ip":"10.0.0.5","src_port":1,"dest_ip":"10.0.0.2","dest_port":445,"proto":"TCP","alert":{"signature_id":1,"signature":"ET EXPLOIT SMB probe","category":"Attempted Administrator Privilege Gain","severity":1}})"
                  "\n");
        eve.close();
        watch.tick(t0.addSecs(2));
        QCOMPARE(notified.size(), 1);
        QCOMPARE(notified[0].severity, QString("critical"));
        const auto logged = readAlertLog(p.alertLog, 10);
        QCOMPARE(logged.size(), 1);
        QCOMPARE(logged[0].title, QString("ET EXPLOIT SMB probe"));
        QCOMPARE(QFile::permissions(p.alertLog) & 0x0077, QFileDevice::Permissions());  // owner only
        // Below the notify level: logged, not notified.
        QVERIFY(eve.open(QIODevice::Append));
        eve.write(R"({"event_type":"alert","src_ip":"10.0.0.7","dest_ip":"10.0.0.2","proto":"UDP","alert":{"signature_id":2,"signature":"ET INFO low thing","category":"Misc","severity":3}})"
                  "\n");
        eve.close();
        watch.tick(t0.addSecs(4));
        QCOMPARE(notified.size(), 1);
        QCOMPARE(readAlertLog(p.alertLog, 10).size(), 2);
        QCOMPARE(readAlertLog(p.alertLog, 10)[0].title, QString("ET INFO low thing"));  // newest first
    }

    void systemTasksOnlyRunAllowlistedArguments() {
        // A stand-in helper that records its arguments; "pkexec" is env, so
        // nothing asks for a password.
        QTemporaryDir dir;
        const QString helper = dir.path() + "/helper";
        put(helper, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/args\"\necho '@@REKTIFY 1 root=1 total=0'\necho \"@@TASK $1 0\"\necho @@DONE\n");
        QFile::setPermissions(helper, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        Backend backend(helper, dir.path(), nullptr, "env");
        QSignalSpy done(&backend, &Backend::operationFinished);
        for (const auto &bad : QList<QStringList>{{"ids-enable", "wlan0;id"}, {"ids-enable", "../x"}, {"tor-enable", "relay"},
                                                  {"mac-random", "yes"}, {"undo", "all"}, {"rm", "-rf"}, {"ids-prestart", ""}}) {
            backend.systemTask(bad[0], bad[1]);
            QVERIFY2(!backend.busy(), qPrintable(bad.join(' ')));
        }
        QVERIFY(!QFile::exists(dir.path() + "/args"));
        backend.systemTask("tor-enable", "client");
        QVERIFY(backend.busy());
        QVERIFY(done.wait(5000));
        QCOMPARE(done.last().value(0).toString(), QString("task-tor-enable"));
        QVERIFY(done.last().value(1).toBool());
        QFile args(dir.path() + "/args");
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll(), QByteArray("tor-enable\nclient\n"));
        // Verbs without an argument take none.
        backend.systemTask("ids-disable", "");
        QVERIFY(done.wait(5000));
        QCOMPARE(done.last().value(0).toString(), QString("task-ids-disable"));
    }

    void proxychainsConfigIsStrictWithProxyDns() {
        const QString conf = Privacy::proxychainsConfig({});
        const QStringList lines = conf.split('\n');
        // Defaults: Tor's SOCKS port, every hop or nothing, names resolved
        // by the proxy (no DNS leak).
        QVERIFY(lines.contains("strict_chain"));
        QVERIFY(!lines.contains("dynamic_chain"));
        QVERIFY(lines.contains("proxy_dns"));
        QVERIFY(lines.contains("remote_dns_subnet 224"));
        QVERIFY(lines.contains("[ProxyList]"));
        QCOMPARE(conf.trimmed().split('\n').last(), QString("socks5 127.0.0.1 9050"));
        const QString dyn = Privacy::proxychainsConfig({{"chain", "dynamic"}, {"proxyDns", false}, {"host", "10.0.0.2"}, {"port", 1080}});
        QVERIFY(dyn.split('\n').contains("dynamic_chain"));
        QVERIFY(!dyn.split('\n').contains("proxy_dns"));
        QVERIFY(dyn.trimmed().endsWith("socks5 10.0.0.2 1080"));
        // Nothing can smuggle another line into the file.
        QVERIFY(Privacy::proxychainsConfig({{"host", "127.0.0.1\nsocks4 6.6.6.6 1"}}).isEmpty());
        QVERIFY(Privacy::proxychainsConfig({{"host", "evil host"}}).isEmpty());
        QVERIFY(Privacy::proxychainsConfig({{"port", 0}}).isEmpty());
        QVERIFY(Privacy::proxychainsConfig({{"port", 70000}}).isEmpty());
        QVERIFY(Privacy::proxychainsConfig({{"chain", "random; rm"}}).isEmpty());
    }

    void proxychainsInstallOnlyWritesItsPath() {
        QTemporaryDir home;
        Privacy privacy(nullptr, home.path());
        const QString conf = Privacy::proxychainsConfig({});
        QCOMPARE(privacy.installProxychains(conf), QString());
        const QString path = home.path() + "/.proxychains/proxychains.conf";
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(f.readAll()), conf);
        f.close();
        // A second install keeps the first as a backup, never deletes it.
        QVERIFY(privacy.installProxychains(Privacy::proxychainsConfig({{"chain", "dynamic"}})).isEmpty());
        QStringList all;
        for (QDirIterator it(home.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();)
            all << it.next().mid(home.path().size() + 1);
        all.sort();
        QCOMPARE(all, QStringList({".proxychains/proxychains.conf", ".proxychains/proxychains.conf.bak"}));
        // Only text from proxychainsConfig is accepted.
        QVERIFY(!privacy.installProxychains("socks4 6.6.6.6 1\n").isEmpty());
    }

    void pingOutputParses() {
        const QString ok = "PING 9.9.9.9 (9.9.9.9) 56(84) bytes of data.\n"
                           "64 bytes from 9.9.9.9: icmp_seq=1 ttl=58 time=11.2 ms\n\n"
                           "--- 9.9.9.9 ping statistics ---\n"
                           "4 packets transmitted, 3 received, 25% packet loss, time 3004ms\n"
                           "rtt min/avg/max/mdev = 11.234/12.500/14.001/1.020 ms\n";
        const QVariantMap p = NetDiag::parsePing(ok);
        QCOMPARE(p.value("sent").toInt(), 4);
        QCOMPARE(p.value("received").toInt(), 3);
        QCOMPARE(p.value("loss").toDouble(), 25.0);
        QCOMPARE(p.value("avgMs").toDouble(), 12.5);
        const QVariantMap none = NetDiag::parsePing("3 packets transmitted, 0 received, +3 errors, 100% packet loss, time 2003ms\n");
        QCOMPARE(none.value("received").toInt(), 0);
        QCOMPARE(none.value("loss").toDouble(), 100.0);
        QVERIFY(!none.contains("avgMs"));
        QVERIFY(NetDiag::parsePing("ping: connect: Network is unreachable").isEmpty());
    }

    void tracepathPmtuParses() {
        QCOMPARE(NetDiag::parseTracepathPmtu(" 1?: [LOCALHOST]                      pmtu 1500\n"
                                             " 1:  _gateway                                            2.105ms\n"
                                             " 2:  10.20.0.1                                           9.876ms pmtu 1492\n"
                                             "     Resume: pmtu 1492 hops 9 back 9 \n"), 1492);
        QCOMPARE(NetDiag::parseTracepathPmtu(" 1?: [LOCALHOST]   pmtu 1500\n 1:  no reply\n"), 1500);
        QCOMPARE(NetDiag::parseTracepathPmtu("tracepath: 9.9.9.9: Name or service not known"), -1);
    }

    void isolationSuggestsPerApp() {
        const QVariantMap firefox = Isolation::suggest("Firefox", "firefox", "Network;WebBrowser;");
        QVERIFY(firefox.value("network").toBool());
        QCOMPARE(firefox.value("home").toString(), QString("none"));
        QCOMPARE(firefox.value("writable").toString(), QString("~/Downloads"));
        QVERIFY(!firefox.value("reason").toString().isEmpty());
        const QVariantMap evince = Isolation::suggest("Document Viewer", "org.gnome.Evince", "GNOME;GTK;Office;Viewer;");
        QVERIFY(!evince.value("network").toBool());
        QVERIFY(evince.value("readable").toString().contains("~/Documents"));
        // Known by name even without categories; unknown apps get the most
        // careful suggestion, never full home access.
        QVERIFY(Isolation::suggest("Signal", "signal-desktop", "").value("network").toBool());
        const QVariantMap unknown = Isolation::suggest("Thing", "thing", "");
        QVERIFY(!unknown.value("network").toBool());
        QVERIFY(unknown.value("home").toString() != "full");
        for (const auto &key : {"network", "gui", "audio", "gpu", "dbus", "home", "writable", "readable", "reason"})
            QVERIFY2(unknown.contains(key), key);
    }

    void idsReportsMissingSuricata() {
        QCOMPARE(Ids::installCommand("yay"), QString("yay -S --needed suricata"));
        QCOMPARE(Ids::installCommand("paru"), QString("paru -S --needed suricata"));
        QVERIFY(Ids::installCommand("").isEmpty());
        QTemporaryDir dir;
        // No suricata on this PATH and no helper settings: the page must say
        // both, and offer the install rather than a toggle that can't work.
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", dir.path().toUtf8());
        Ids ids(nullptr, dir.path() + "/lib", Paths::under(dir.path()));
        qputenv("PATH", path);
        QVERIFY(!ids.suricataInstalled());
        QVERIFY(!ids.helperReady());
        QVERIFY(ids.suricataState().contains("not installed"));
    }
};

int runRektifyIdsTests(int argc, char **argv)
{
    RektifyIdsTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "rektify_ids_tests.moc"
