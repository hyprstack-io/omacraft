. "$REKTIFY_LIB"
has cryptsetup || not_applicable "cryptsetup is not installed."
devices=$(lsblk -rpno NAME,FSTYPE 2>/dev/null | awk '$2 == "crypto_LUKS" { print $1 }')
[ -n "$devices" ] || not_applicable "No LUKS-encrypted devices found."
needs_root
bad=0
for dev in $devices; do
    dump=$(cryptsetup luksDump "$dev" 2>/dev/null) || { echo "[FAIL] $dev: could not read the LUKS header"; bad=1; continue; }
    version=$(echo "$dump" | awk '/^Version:/ { print $2; exit }')
    if [ "$version" = 1 ]; then
        echo "[FAIL] $dev: LUKS1, whose key slots use PBKDF2"; bad=1; continue
    fi
    kdfs=$(echo "$dump" | awk '/^[[:space:]]*PBKDF:/ { print $2 }' | sort | uniq -c | awk '{ printf "%s%s x%s", sep, $2, $1; sep = ", " }')
    if echo "$dump" | grep -qE '^[[:space:]]*PBKDF:[[:space:]]+pbkdf2'; then
        echo "[FAIL] $dev: LUKS2, key slots: $kdfs"; bad=1
    else
        echo "[ok]   $dev: LUKS2, key slots: $kdfs"
    fi
done
[ $bad = 0 ] && pass || fail
