. "$REKTIFY_LIB"
f=/etc/ld.so.preload
if [ ! -e "$f" ]; then pass "$f does not exist."; fi
[ -r "$f" ] || needs_root
entries=$(grep -vE '^[[:space:]]*(#|$)' "$f" | tr ' :' '\n\n' | grep -v '^$')
[ -n "$entries" ] || pass "$f exists but is empty."
bad=0
for lib in $entries; do
    if owner=$(pacman -Qqo "$lib" 2>/dev/null); then echo "[note] $lib (from package $owner)"
    else echo "[FAIL] $lib is not from any package"; bad=1; fi
done
[ $bad = 0 ] && fail "Every program on the system loads these libraries. Make sure you installed them on purpose." || fail "A library from outside any package is injected into every program. Treat this as a possible rootkit."
