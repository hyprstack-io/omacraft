. "$REKTIFY_LIB"
has arch-audit && pass "$(pacman -Q arch-audit)" || fail "arch-audit is not installed."
