. "$REKTIFY_LIB"
bad=0
for g in docker lxd incus-admin disk; do
    entry=$(getent group "$g") || continue
    members=$(echo "$entry" | cut -d: -f4)
    gid=$(echo "$entry" | cut -d: -f3)
    primary=$(awk -F: -v gid="$gid" '$4 == gid && $3 >= 1000 { print $1 }' /etc/passwd | tr '\n' ',')
    members=$(echo "$members,$primary" | tr ',' '\n' | grep -v '^$' | sort -u | tr '\n' ' ')
    if [ -n "$members" ]; then echo "[FAIL] $g: $members"; bad=1
    else echo "[ok]   $g has no members"; fi
done
[ $bad = 0 ] && pass "No account is in a group that grants root without a password." || fail
