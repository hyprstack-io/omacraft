# Prints "file PATH" or "dir PATH" for each problem. Shared by check and fix.
prune='( -path /var/tmp -o -path /var/lib/docker -o -path /var/lib/containers -o -path /var/lib/containerd -o -path /var/lib/machines -o -path /var/lib/lxc -o -path /var/cache -o -path /var/spool -o -path /var/lib/flatpak -o -path /proc -o -path /sys -o -path /dev -o -path /run -o -path /tmp ) -prune'
for root in /etc /usr /boot /opt /var; do
    [ -d "$root" ] || continue
    find "$root" -xdev $prune -o -type f -perm -0002 -print 2>/dev/null | sed 's/^/file /'
    find "$root" -xdev $prune -o -type d -perm -0002 ! -perm -1000 -print 2>/dev/null | sed 's/^/dir /'
done
