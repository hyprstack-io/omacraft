. "$REKTIFY_LIB"
needs_root
found=$(bash "$(dirname "$0")/find.sh")
[ -z "$found" ] && pass "No world-writable system files or unprotected directories."
echo "$found" | head -n 100 | sed 's/^/  /'
[ "$(echo "$found" | wc -l)" -gt 100 ] && echo "  ... and $(( $(echo "$found" | wc -l) - 100 )) more"
fail
