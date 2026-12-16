pkgs=$(pacman -Qkk 2>&1 | grep -E '^warning: [^:]+: /usr/.*\((SHA256 checksum|MD5 checksum|Size) mismatch\)' | grep -vE '/usr/share/' \
    | sed -E 's/^warning: ([^:]+):.*/\1/' | sort -u)
[ -n "$pkgs" ] || { echo "Nothing to reinstall."; exit 0; }
failed=0
for pkg in $pkgs; do reinstall_same_version "$pkg" || failed=1; done
exit $failed
