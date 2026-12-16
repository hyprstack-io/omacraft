. "$REKTIFY_LIB"
require_sshd
needs_root
bad=0
report() { if [ "$2" = ok ]; then echo "[ok]   $1"; else echo "[FAIL] $1"; bad=1; fi; }
v=$(sshd_value x11forwarding);        [ "$v" = no ] && report "X11Forwarding $v" ok || report "X11Forwarding $v (should be no)"
v=$(sshd_value maxauthtries);         [ "${v:-6}" -le 4 ] && report "MaxAuthTries $v" ok || report "MaxAuthTries $v (should be 4 or less)"
v=$(sshd_value permitemptypasswords); [ "$v" = no ] && report "PermitEmptyPasswords $v" ok || report "PermitEmptyPasswords $v (should be no)"
v=$(sshd_value loglevel);             [[ $v == verbose || $v == info ]] && report "LogLevel $v" ok || report "LogLevel $v (should be VERBOSE or INFO)"
v=$(sshd_value logingracetime);       [ "${v:-120}" -le 60 ] 2>/dev/null && report "LoginGraceTime $v" ok || report "LoginGraceTime $v (should be 60 or less)"
v=$(sshd_value maxstartups);          IFS=: read -r ms_start ms_rate ms_full <<< "${v:-10:30:100}"
[ "${ms_start:-99}" -le 10 ] && [ "${ms_rate:-99}" -le 30 ] && [ "${ms_full:-999}" -le 60 ] 2>/dev/null \
    && report "MaxStartups $v" ok || report "MaxStartups $v (should be 10:30:60 or stricter)"
[ $bad = 0 ] && pass || fail
