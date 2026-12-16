. "$REKTIFY_LIB"
bad=0
conf=$(systemd-analyze cat-config systemd/coredump.conf 2>/dev/null)
storage=$(echo "$conf" | grep -E '^[[:space:]]*Storage=' | tail -n 1 | cut -d= -f2 | tr -d ' ')
size=$(echo "$conf" | grep -E '^[[:space:]]*ProcessSizeMax=' | tail -n 1 | cut -d= -f2 | tr -d ' ')
if [ "$storage" = none ]; then echo "[ok]   systemd-coredump Storage=none"
else echo "[FAIL] systemd-coredump Storage=${storage:-external (the default)} (should be none)"; bad=1; fi
if [ "$size" = 0 ]; then echo "[ok]   systemd-coredump ProcessSizeMax=0"
else echo "[FAIL] systemd-coredump ProcessSizeMax=${size:-2G (the default)} (should be 0)"; bad=1; fi
if grep -hsE '^[[:space:]]*\*[[:space:]]+hard[[:space:]]+core[[:space:]]+0([[:space:]]|$)' /etc/security/limits.conf /etc/security/limits.d/*.conf | grep -q .; then
    echo "[ok]   limits.conf: * hard core 0"
else
    echo "[FAIL] /etc/security/limits.conf has no '* hard core 0'"; bad=1
fi
[ $bad = 0 ] && pass || fail
