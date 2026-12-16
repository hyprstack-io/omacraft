. "$REKTIFY_LIB"
bad=0
check_sysctls kernel.randomize_va_space=2 kernel.kexec_load_disabled=1 || bad=1
sysrq=$(sysctl -n kernel.sysrq)
case $sysrq in
    0|16) echo "[ok]   kernel.sysrq = $sysrq" ;;
    *)    echo "[FAIL] kernel.sysrq = $sysrq (should be 0 or 16)"; bad=1 ;;
esac
[ $bad = 0 ] && pass || fail
