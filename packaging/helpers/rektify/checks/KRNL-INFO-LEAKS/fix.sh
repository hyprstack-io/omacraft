. "$REKTIFY_LIB"
install_sysctl 90-hyprsec-kernel-info.conf "kernel.kptr_restrict = 2" "kernel.dmesg_restrict = 1" "kernel.perf_event_paranoid = 2"
