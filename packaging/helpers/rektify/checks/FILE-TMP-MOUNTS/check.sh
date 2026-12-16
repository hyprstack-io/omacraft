. "$REKTIFY_LIB"
bad=0
for mp in /tmp /dev/shm; do
    opts=$(findmnt -n -o OPTIONS --mountpoint "$mp" 2>/dev/null)
    if [ -z "$opts" ]; then echo "[FAIL] $mp is not a separate mount"; bad=1; continue; fi
    missing=
    for o in nodev nosuid; do [[ ,$opts, == *,$o,* ]] || missing="$missing $o"; done
    if [ -z "$missing" ]; then echo "[ok]   $mp ($opts)"
    else echo "[FAIL] $mp is missing:$missing"; bad=1; fi
done
[ $bad = 0 ] && pass || fail
