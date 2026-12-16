. "$REKTIFY_LIB"
bad=0; count=0
while read -r name type _; do
    count=$((count + 1))
    if [[ $name == /dev/zram* ]]; then
        echo "[ok]   $name (zram, in memory)"
    elif [ "$type" = file ]; then
        if on_encrypted_device "$name"; then echo "[ok]   $name (file on encrypted filesystem)"
        else echo "[FAIL] $name (file on unencrypted filesystem)"; bad=1; fi
    elif lsblk -s -n -o TYPE "$name" 2>/dev/null | grep -qx crypt || device_is_crypt "$(block_name "$name")"; then
        echo "[ok]   $name (encrypted partition)"
    else
        echo "[FAIL] $name (unencrypted partition)"; bad=1
    fi
done < <(tail -n +2 /proc/swaps)
[ $count = 0 ] && pass "No swap is active."
[ $bad = 0 ] && pass || fail
