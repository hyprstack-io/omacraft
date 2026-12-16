. "$REKTIFY_LIB"
install_sshd_dropin 05-hyprsec-options.conf "X11Forwarding no" "MaxAuthTries 3" "PermitEmptyPasswords no" "LogLevel VERBOSE" "LoginGraceTime 30" "MaxStartups 10:30:60"
