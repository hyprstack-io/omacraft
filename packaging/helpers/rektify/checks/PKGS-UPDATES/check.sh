. "$REKTIFY_LIB"
last=$(grep 'starting full system upgrade' /var/log/pacman.log 2>/dev/null | tail -n 1 | grep -oE '^\[[^]]+\]' | tr -d '[]')
[ -n "$last" ] || fail "No full system upgrade is recorded in /var/log/pacman.log."
then=$(date -d "$last" +%s 2>/dev/null) || fail "Could not read the date '$last'."
days=$(( ($(date +%s) - then) / 86400 ))
echo "Last full upgrade: $last ($days days ago)"
pending=
if has checkupdates; then
    pending=$(timeout 60 checkupdates 2>/dev/null | wc -l)
    echo "Pending updates: $pending"
fi
[ "$days" -gt 14 ] && fail "Upgrade at least every two weeks."
[ -n "$pending" ] && [ "$pending" -gt 0 ] && [ "$days" -gt 7 ] && fail "Updates are waiting."
pass
