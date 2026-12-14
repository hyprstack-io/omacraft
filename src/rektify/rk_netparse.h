// Copied from REKTify (src/netparse.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// Parsers for what the network views read: sockets from ss, kernel counters
// from /proc/net, tcpdump's one-line packet summaries, and firewall rules from
// nft, iptables-save, ufw and firewalld. Pure functions, so tests feed them
// captured text.
namespace Net {

// -- Services ----------------------------------------------------------------

struct Service {
    QString name;          // ssh, http, postgresql…
    QString label;         // what a person calls it
    bool plaintext = false;  // credentials or content cross the wire unencrypted
    QString exposure;      // severity when reachable from the network: critical…info
};

// What usually listens on a port. Unknown ports get an empty name.
Service service(int port, const QString &proto = "tcp");
// Ports worth trying in a quick scan: every port the service table knows.
QVector<int> commonPorts();

// -- Sockets (ss -Htuanp) ------------------------------------------------------

struct Socket {
    QString proto;     // tcp, udp
    QString state;     // LISTEN, ESTAB, UNCONN…
    QString local;     // address without brackets or %iface
    QString localIface;
    int localPort = 0;
    QString peer;
    int peerPort = 0;
    QString process;   // empty when it belongs to another user and we're not root
    int pid = 0;

    bool listening() const;
    bool loopbackOnly() const;   // 127.x, ::1, or bound to lo
    bool allInterfaces() const;  // 0.0.0.0, ::, *
    bool containerOnly() const;  // bound to a Docker/libvirt/podman bridge
};

QVector<Socket> parseSockets(const QString &ssOutput);

// -- Kernel counters -------------------------------------------------------------

// /proc/net/snmp and /proc/net/netstat: "Tcp.InSegs" -> value.
QHash<QString, qint64> parseSnmp(const QString &text);

struct InterfaceCounters {
    QString name;
    qint64 rxBytes = 0, rxPackets = 0, txBytes = 0, txPackets = 0;
};
// /proc/net/dev.
QVector<InterfaceCounters> parseNetDev(const QString &text);

// -- Packets (tcpdump -nn -tt -l) ------------------------------------------------

struct Packet {
    double time = 0;
    QString iface;      // with -i any
    QString direction;  // In, Out, or empty
    QString family;     // IP, IP6, ARP
    QString proto;      // TCP, UDP, DNS, HTTP, TLS, QUIC, ICMP, ARP, DHCP, mDNS, NTP, FTP, SSH…
    QString src, dst;
    int sport = -1, dport = -1;
    int length = 0;
    QString info;
    bool plaintext = false;

    QVariantMap toMap() const;
};

// Returns false for lines that aren't packet summaries (tcpdump's banner).
bool parsePacket(const QString &line, Packet *out);

// Capture presets the helper accepts, and their tcpdump filters.
QStringList capturePresets();

// -- Firewall --------------------------------------------------------------------

struct FwRule {
    QString backend;    // nftables, iptables, ip6tables, ufw, firewalld
    QString family;     // inet, ip, ip6, …
    QString table;
    QString chain;
    QString action;     // accept, drop, reject, limit, jump, return, log, other
    QString direction;  // in, out, forward, or empty
    QString proto;      // tcp, udp, or empty for any
    QString ports;      // "22", "80,443", "8000-8100", or empty for any
    QString source;     // CIDR/address, or empty for anywhere
    QString iface;
    QString comment;
    QString text;       // the rule as the tool prints it

    QVariantMap toMap() const;
};

struct FwChain {
    QString backend, family, table, name, hook, policy;
    int priority = 0;
    int rules = 0;
};

struct UfwStatus {
    bool active = false;
    QString logging;
    QString defaultIn, defaultOut, defaultRouted;
    QVector<FwRule> rules;
};

struct FirewalldZone {
    QString name;
    bool active = false;
    QString target;
    QStringList interfaces, sources, services, ports, richRules;
};

struct DnsStatus {
    QString dnssec;        // yes, no, allow-downgrade, or with "/supported"
    bool dnsOverTls = false;
    bool llmnr = false, mdns = false;
    QStringList servers;
    QString resolvConfMode;
    bool dnsmasq = false;  // running
    QStringList dnsmasqConfig;  // active lines
};

struct FirewallReport {
    bool collected = false;   // the helper ran as root
    QHash<QString, QString> services;  // ufw, firewalld, nftables, iptables -> active/inactive
    QVector<FwChain> chains;
    QVector<FwRule> rules;     // nftables native + iptables + ip6tables
    UfwStatus ufw;
    QVector<FirewalldZone> zones;
    DnsStatus dns;
    QHash<QString, QString> raw;  // backend -> text as printed

    QString manager() const;   // ufw, firewalld, nftables, iptables, or empty
};

void parseNftJson(const QByteArray &json, FirewallReport *report);
void parseIptablesSave(const QString &text, const QString &backend, FirewallReport *report);
UfwStatus parseUfwStatus(const QString &text);
QVector<FirewalldZone> parseFirewalldZones(const QString &text);
DnsStatus parseResolvectl(const QString &text);
// The helper's "@@FW name" sections, keyed by name.
FirewallReport parseFirewallSections(const QHash<QString, QString> &sections);

// Whether inbound traffic to proto/port is let through by the manager in
// charge: "blocked", "allowed", or "unknown" (no report, or rules too complex).
QString inboundVerdict(const FirewallReport &report, const QString &proto, int port);

// -- Addresses -------------------------------------------------------------------

// Private, loopback, link-local, CGNAT or ULA: the ranges the port scanner
// is willing to touch.
bool isPrivateAddress(const QString &address);
// "192.168.1.0/24", "10.0.0.5", "fd00::1" -> the IPv4 hosts to scan (at most
// 1024), or an error.
QStringList expandTargets(const QString &spec, QString *error);
// "22,80,443,8000-8100" -> ports, or an error.
QVector<int> parsePortList(const QString &spec, QString *error);

}  // namespace Net
