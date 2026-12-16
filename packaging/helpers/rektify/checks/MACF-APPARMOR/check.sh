. "$REKTIFY_LIB"
lsm=$(cat /sys/kernel/security/lsm 2>/dev/null)
echo "Active security modules: ${lsm:-unknown}"
bad=0
[[ ,$lsm, == *,apparmor,* ]] || { echo "[FAIL] apparmor is not an active LSM"; bad=1; }
installed apparmor || { echo "[FAIL] the apparmor package is not installed"; bad=1; }
systemctl is-enabled --quiet apparmor.service 2>/dev/null || { echo "[FAIL] apparmor.service is not enabled"; bad=1; }
[ $bad = 0 ] && pass "AppArmor is active." || fail
