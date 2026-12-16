. "$REKTIFY_LIB"
check_sysctls "kernel.unprivileged_bpf_disabled>=1" net.core.bpf_jit_harden=2 && pass || fail
