pragma Singleton
import QtQuick

// Colors and text helpers shared by every view. The accent comes from the
// brand (Gruvbox green) or the Omarchy theme (see theme.cpp); everything
// else is Gruvbox dark (hard), matching the REKTify icon and web app.
QtObject {
    readonly property color bg: "#141617"
    readonly property color surface: "#1d2021"
    readonly property color raised: "#282828"
    readonly property color border: "#3c3836"
    readonly property color text: "#ebdbb2"
    readonly property color muted: "#a89984"
    readonly property color faint: "#7c6f64"
    readonly property color good: "#b8bb26"
    readonly property color warn: "#fabd2f"
    readonly property color bad: "#fb4934"
    readonly property color root: "#d3869b"
    readonly property string mono: "monospace"

    function severityColor(severity) {
        switch (severity) {
        case "critical": return "#fb4934"
        case "high": return "#fe8019"
        case "medium": return "#fabd2f"
        case "low": return "#83a598"
        default: return muted
        }
    }

    function statusColor(status, severity) {
        switch (status) {
        case "pass": return good
        case "fail": return severityColor(severity)
        case "root": return root
        case "error": return bad
        default: return faint
        }
    }

    function statusLabel(status) {
        switch (status) {
        case "pass": return "Passed"
        case "fail": return "Needs attention"
        case "na": return "Not applicable"
        case "root": return "Needs admin to check"
        case "error": return "Check failed"
        default: return "Not checked yet"
        }
    }

    // Which tool a checklist entry came from. Hues stay clear of the
    // severity colours so the two never read as the same thing.
    function sourceColor(source) {
        switch (source) {
        case "hardening": return theme.accent
        case "wazuh": return "#83a598"
        case "cve": return "#d3869b"
        case "fim": return "#8ec07c"
        case "rkhunter": return "#689d6a"
        case "network": return "#458588"
        case "link": return "#b16286"
        default: return muted
        }
    }

    function sourceLabel(source) {
        switch (source) {
        case "hardening": return "Hardening"
        case "wazuh": return "Wazuh SCA"
        case "cve": return "CVE"
        case "fim": return "File integrity"
        case "rkhunter": return "rkhunter"
        case "network": return "Network"
        case "link": return "Links & email"
        default: return source
        }
    }

    function stateLabel(state) {
        switch (state) {
        case "open": return "Open"
        case "reviewed": return "Reviewed"
        case "explained": return "Not a gap here"
        default: return state
        }
    }

    function escapeHtml(s) {
        return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }

    // Remediation steps use `backticks` for commands and indented lines for
    // file contents; render both in monospace so they're easy to copy.
    function rich(s, accent) {
        let lines = escapeHtml(s).split("\n").map(function(line) {
            const indented = line.match(/^  (.*)$/)
            if (indented)
                return "<span style=\"font-family:monospace; color:" + accent + "\">&nbsp;&nbsp;"
                        + indented[1].replace(/ /g, "&nbsp;") + "</span>"
            return line.replace(/`([^`]+)`/g, "<span style=\"font-family:monospace; color:" + accent + "\">$1</span>")
        })
        return lines.join("<br>")
    }

    // Network helpers.
    function bytes(n) {
        const units = ["B", "KB", "MB", "GB", "TB"]
        let i = 0
        n = Number(n) || 0
        while (n >= 1024 && i < units.length - 1) { n /= 1024; ++i }
        return (i === 0 ? n.toFixed(0) : n.toFixed(n < 10 ? 1 : 0)) + " " + units[i]
    }
    function rate(n) { return bytes(n) + "/s" }
    function perSecond(n) { n = Number(n) || 0; return n < 10 ? n.toFixed(1) : n.toFixed(0) }

    function protoColor(p) {
        switch (p) {
        case "TCP": return "#83a598"
        case "UDP": return "#d3869b"
        case "DNS": case "mDNS": case "LLMNR": return "#fabd2f"
        case "DoT": return "#b8bb26"
        case "HTTP": case "FTP": case "Telnet": case "POP3": case "IMAP": case "SMTP": return "#fb4934"
        case "TLS": case "QUIC": case "SSH": case "WireGuard": return "#b8bb26"
        case "ICMP": case "ICMPv6": return "#8ec07c"
        case "ARP": case "DHCP": case "NTP": case "SSDP": return "#a89984"
        default: return muted
        }
    }

    function verdictLabel(v) {
        switch (v) {
        case "local": return "This computer only"
        case "containers": return "Containers only"
        case "blocked": return "Firewall blocks it"
        case "allowed": return "Reachable from the network"
        default: return "Audit the firewall to know"
        }
    }
    function verdictColor(v) {
        switch (v) {
        case "local": return good
        case "containers": return good
        case "blocked": return good
        case "allowed": return bad
        default: return warn
        }
    }
}
