. "$REKTIFY_LIB"
[ -d /proc/sys/net/ipv6 ] || not_applicable "IPv6 is disabled on this system."
check_sysctls net.ipv6.conf.all.accept_redirects=0 net.ipv6.conf.default.accept_redirects=0 \
    net.ipv6.conf.all.accept_source_route=0 net.ipv6.conf.default.accept_source_route=0 && pass || fail
