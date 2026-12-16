. "$REKTIFY_LIB"
list=$(pacman -Qm 2>/dev/null)
[ -z "$list" ] && pass "Every package comes from a configured repository."
echo "$(echo "$list" | wc -l) packages are not in any configured repository:"
echo "$list" | sed 's/^/  /'
fail
