. "$REKTIFY_LIB"
has auditctl || not_applicable "The audit framework is not installed (see ACCT-AUDITD)."
systemctl is-active --quiet auditd.service || not_applicable "auditd is not running (see ACCT-AUDITD)."
needs_root
rules=$(auditctl -l 2>/dev/null)
count=$(echo "$rules" | grep -cvE '^(No rules|$)')
echo "$count audit rules loaded."
missing=
for key in identity scope modules time-change logins session perm_mod access mounts delete MAC-policy; do
    echo "$rules" | grep -q "key=$key\|-k $key" || missing="$missing $key"
done
[ -z "$missing" ] && pass "Account, sudo, login, permission, mount, deletion, module, clock and MAC policy events are audited."
fail "Not watched:$missing"
