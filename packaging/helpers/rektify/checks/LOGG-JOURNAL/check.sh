. "$REKTIFY_LIB"
storage=$(systemd-analyze cat-config systemd/journald.conf 2>/dev/null | grep -E '^[[:space:]]*Storage=' | tail -n 1 | cut -d= -f2)
storage=${storage:-auto}
echo "Storage=$storage"
case $storage in
    persistent) pass ;;
    auto) [ -d /var/log/journal ] && pass "/var/log/journal exists, so logs are kept on disk." || fail "/var/log/journal is missing, so logs live only in memory." ;;
    *) fail ;;
esac
