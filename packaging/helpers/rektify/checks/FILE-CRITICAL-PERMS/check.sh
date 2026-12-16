. "$REKTIFY_LIB"
bad=0
while read -r path max owner; do
    [ -e "$path" ] || continue
    mode=$(stat -c %a "$path"); who=$(stat -c %U "$path")
    if [ $(( 8#$mode & ~8#$max )) = 0 ] && [ "$who" = "$owner" ]; then
        echo "[ok]   $path $mode $who"
    else
        echo "[FAIL] $path $mode $who (should be $max or stricter, owned by $owner)"; bad=1
    fi
done < "$(dirname "$0")/perms.list"
[ $bad = 0 ] && pass || fail
