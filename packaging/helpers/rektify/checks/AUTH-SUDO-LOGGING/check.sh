. "$REKTIFY_LIB"
needs_root
has sudo || not_applicable "sudo is not installed."
bad=0
grep -qhE '^[[:space:]]*Defaults([[:space:]]|.*,)[[:space:]]*use_pty' /etc/sudoers /etc/sudoers.d/* 2>/dev/null \
    && echo "[ok]   Defaults use_pty" || { echo "[FAIL] Defaults use_pty is not set"; bad=1; }
grep -qhE '^[[:space:]]*Defaults([[:space:]]|.*,)[[:space:]]*logfile[[:space:]]*=' /etc/sudoers /etc/sudoers.d/* 2>/dev/null \
    && echo "[ok]   Defaults logfile" || { echo "[FAIL] Defaults logfile is not set"; bad=1; }
[ $bad = 0 ] && pass || fail
