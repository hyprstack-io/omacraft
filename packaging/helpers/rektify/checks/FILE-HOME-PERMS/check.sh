. "$REKTIFY_LIB"
bad=0; any=0
for d in /home/*/; do
    d=${d%/}; [ -d "$d" ] || continue; any=1
    mode=$(stat -c %a "$d")
    if [ $(( 8#$mode & 8#027 )) = 0 ]; then echo "[ok]   $d $mode"
    else echo "[FAIL] $d $mode (others can get in)"; bad=1; fi
done
[ $any = 1 ] || not_applicable "There are no directories in /home."
[ $bad = 0 ] && pass || fail
