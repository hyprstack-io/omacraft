. "$REKTIFY_LIB"
has arch-audit || not_applicable "arch-audit is not installed (see PKGS-AUDIT-TOOL)."
out=$(timeout 60 arch-audit -u 2>&1); code=$?
[ $code = 0 ] || { echo "$out"; fail "arch-audit could not reach security.archlinux.org."; }
[ -z "$out" ] && pass "No upgradable vulnerable packages."
echo "$out"
fail
