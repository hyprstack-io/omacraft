. "$REKTIFY_LIB"
bad=0
for f in /etc/pam.d/su /etc/pam.d/su-l; do
    [ -f "$f" ] || continue
    if grep -qE '^[[:space:]]*auth[[:space:]]+required[[:space:]]+pam_wheel\.so([[:space:]]|$)' "$f"; then
        echo "[ok]   $f only lets members of wheel use su"
    else
        echo "[FAIL] $f lets any user try su"; bad=1
    fi
done
echo "wheel members: $(getent group wheel | cut -d: -f4)"
[ $bad = 0 ] && pass || fail
