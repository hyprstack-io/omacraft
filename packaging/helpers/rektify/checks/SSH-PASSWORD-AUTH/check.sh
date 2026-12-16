. "$REKTIFY_LIB"
require_sshd
needs_root
bad=0
for key in passwordauthentication kbdinteractiveauthentication; do
    value=$(sshd_value $key)
    if [ "$value" = no ]; then echo "[ok]   $key no"; else echo "[FAIL] $key ${value:-unknown}"; bad=1; fi
done
[ $bad = 0 ] && pass || fail
