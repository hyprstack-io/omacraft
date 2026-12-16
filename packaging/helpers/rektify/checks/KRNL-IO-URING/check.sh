. "$REKTIFY_LIB"
sysctl -n kernel.io_uring_disabled > /dev/null 2>&1 || not_applicable "This kernel has no kernel.io_uring_disabled setting (it needs Linux 6.6 or newer)."
check_sysctls "kernel.io_uring_disabled>=1" && pass || fail
