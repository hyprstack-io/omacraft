. "$REKTIFY_LIB"
while read -r path max owner; do
    [ -e "$path" ] || continue
    mode=$(stat -c %a "$path")
    [ "$(stat -c %U "$path")" = "$owner" ] || set_owner "$owner" "$path"
    [ $(( 8#$mode & ~8#$max )) = 0 ] || set_mode "$max" "$path"
done < "$(dirname "$0")/perms.list"
