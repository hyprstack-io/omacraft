. "$REKTIFY_LIB"
conf=/etc/systemd/coredump.conf
[ -f "$conf" ] || printf '[Coredump]\n' | install_file "$conf"
# Wazuh's CIS policy reads this file, not drop-ins, so the settings go here.
set_keyword "$conf" Storage none "="
set_keyword "$conf" ProcessSizeMax 0 "="
limits=/etc/security/limits.conf
if ! grep -qE '^[[:space:]]*\*[[:space:]]+hard[[:space:]]+core[[:space:]]+0([[:space:]]|$)' "$limits" 2>/dev/null; then
    { cat "$limits" 2>/dev/null; echo "# Added by REKTify: no core dumps for anyone."; echo "*               hard    core            0"; } \
        | install_file "$limits" "$( [ -f "$limits" ] && stat -c %a "$limits" || echo 644)"
fi
