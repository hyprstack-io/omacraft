. "$REKTIFY_LIB"
install_sysctl 90-hyprsec-attack-surface.conf "dev.tty.ldisc_autoload = 0" "vm.unprivileged_userfaultfd = 0" "vm.mmap_min_addr = 65536"
