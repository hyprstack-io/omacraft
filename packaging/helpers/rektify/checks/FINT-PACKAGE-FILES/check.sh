. "$REKTIFY_LIB"
needs_root
modified=$(pacman -Qkk 2>&1 | grep -E '^warning: [^:]+: /usr/.*\((SHA256 checksum|MD5 checksum|Size) mismatch\)' | grep -vE '/usr/share/' )
[ -z "$modified" ] && pass "Every program file and library matches its package."
echo "$modified" | sed 's/^warning: /  /'
fail
