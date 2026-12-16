. "$REKTIFY_LIB"
found=0; bad=0
for mp in /boot /efi /boot/efi; do
    line=$(findmnt -n -o FSTYPE,OPTIONS --mountpoint "$mp" 2>/dev/null) || continue
    [ "${line%% *}" = vfat ] || continue
    found=1
    opts=${line#* }
    if [[ ,$opts, =~ ,(fmask|umask)=0?077, ]] && { [[ ,$opts, =~ ,dmask=0?077, ]] || [[ ,$opts, =~ ,umask=0?077, ]]; }; then
        echo "[ok]   $mp: $opts"
    else
        echo "[FAIL] $mp: $opts"; bad=1
    fi
done
[ $found = 1 ] || not_applicable "No FAT boot partition is mounted."
[ $bad = 0 ] && pass || fail
