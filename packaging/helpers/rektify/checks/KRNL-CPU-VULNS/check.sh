. "$REKTIFY_LIB"
dir=/sys/devices/system/cpu/vulnerabilities
[ -d "$dir" ] || not_applicable "This kernel does not report CPU vulnerabilities."
bad=0
for f in "$dir"/*; do
    state=$(cat "$f" 2>/dev/null)
    case $state in
        Vulnerable*) echo "[FAIL] $(basename "$f"): $state"; bad=1 ;;
        *)           echo "[ok]   $(basename "$f"): $state" ;;
    esac
done
for flag in mitigations=off nospectre_v1 nospectre_v2 nopti nospec_store_bypass_disable mds=off tsx=on; do
    if tr ' ' '\n' < /proc/cmdline | grep -qx "$flag"; then
        echo "[FAIL] kernel command line contains $flag"; bad=1
    fi
done
[ $bad = 0 ] && pass || fail
