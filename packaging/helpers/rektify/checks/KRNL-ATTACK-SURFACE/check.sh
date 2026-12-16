. "$REKTIFY_LIB"
check_sysctls dev.tty.ldisc_autoload=0 vm.unprivileged_userfaultfd=0 "vm.mmap_min_addr>=65536" && pass || fail
