. "$REKTIFY_LIB"
check_sysctls kernel.kptr_restrict=2 kernel.dmesg_restrict=1 "kernel.perf_event_paranoid>=2" && pass || fail
