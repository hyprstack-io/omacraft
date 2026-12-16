. "$REKTIFY_LIB"
installed audit || fail "The audit package is not installed."
systemctl is-active --quiet auditd.service && pass "auditd is running." || fail "auditd is installed but not running."
