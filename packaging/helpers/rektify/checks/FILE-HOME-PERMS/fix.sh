. "$REKTIFY_LIB"
for d in /home/*/; do
    d=${d%/}; [ -d "$d" ] || continue
    [ $(( 8#$(stat -c %a "$d") & 8#027 )) = 0 ] || set_mode 700 "$d"
done
