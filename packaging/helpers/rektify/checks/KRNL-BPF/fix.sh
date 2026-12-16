. "$REKTIFY_LIB"
install_sysctl 90-hyprsec-bpf.conf "kernel.unprivileged_bpf_disabled = 1" "net.core.bpf_jit_harden = 2"
