. "$REKTIFY_LIB"
check_sysctls "kernel.yama.ptrace_scope>=1" && pass || fail
