// Copied from REKTify (src/rulegen.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// Generates firewall rules, DNS resolver settings and app sandbox profiles
// for the user to review and apply. The output ends up pasted into a root
// shell or installed under /etc, so every field is checked against a strict
// pattern first and nothing is passed through unchecked.
namespace RuleGen {

struct FirewallRule {
    QString action = "deny";   // allow, deny, reject, limit
    QString direction = "in";  // in, out
    QString proto = "tcp";     // tcp, udp, any
    QString ports;             // "22", "80,443", "8000-8100"; empty = every port
    QString source;            // address or CIDR; empty = anywhere
    QString iface;             // empty = every interface
    QString comment;

    static FirewallRule fromMap(const QVariantMap &m);
};

struct Output {
    QString error;          // empty when everything validated
    QVariantList files;     // [{tool, title, path, content, apply}]
};

Output firewall(const QVector<FirewallRule> &rules);

struct DnsOptions {
    QString resolver = "systemd-resolved";  // systemd-resolved, dnsmasq
    QString upstream = "quad9";              // quad9, cloudflare, mullvad, custom
    QString custom;                          // "IP#hostname" for custom (space separated)
    bool dnssec = true;
    bool dnsOverTls = true;
    bool disableLlmnr = true;
    bool disableMdns = false;
    bool rebindProtection = true;            // dnsmasq

    static DnsOptions fromMap(const QVariantMap &m);
};

Output dns(const DnsOptions &options);

struct Sandbox {
    QString name;         // profile name, e.g. "firefox"
    QString exec;         // absolute path of the program
    bool network = false;
    bool gui = true;      // Wayland (and X11 through Xwayland)
    bool audio = false;
    bool gpu = true;
    bool dbus = false;
    QString home = "none";   // none (empty home), readonly, full
    QStringList writable;    // paths it may write, ~/… or /…
    QStringList readable;    // extra read-only paths

    static Sandbox fromMap(const QVariantMap &m);
};

Output sandbox(const Sandbox &s);

// Shared validators, also used by the UI to show errors as you type.
bool validPorts(const QString &ports);
bool validSource(const QString &source);
bool validIface(const QString &iface);
bool validComment(const QString &comment);
bool validName(const QString &name);
bool validSandboxPath(const QString &path);

}  // namespace RuleGen
