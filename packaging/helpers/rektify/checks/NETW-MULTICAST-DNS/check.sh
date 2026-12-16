. "$REKTIFY_LIB"
bad=0
if systemctl is-active --quiet systemd-resolved.service && has resolvectl; then
    protocols=$(resolvectl status 2>/dev/null | awk '/^Global/ { g = 1; next } g && /Protocols:/ { sub(/.*Protocols: */, ""); print; exit }')
    echo "systemd-resolved: ${protocols:-unknown}"
    for p in LLMNR mDNS; do
        if [[ " $protocols " == *" +$p "* ]]; then echo "[FAIL] systemd-resolved answers and trusts $p"; bad=1
        else echo "[ok]   systemd-resolved $p is off"; fi
    done
else
    echo "systemd-resolved is not running."
fi
if systemctl is-active --quiet avahi-daemon.service; then
    echo "[note] avahi-daemon is running (mDNS for printers and file sharing); disable it if you don't use network discovery."
fi
[ $bad = 0 ] && pass || fail
