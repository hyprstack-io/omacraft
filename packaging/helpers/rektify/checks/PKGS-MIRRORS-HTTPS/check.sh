. "$REKTIFY_LIB"
files=$( { echo /etc/pacman.conf; awk -F'=' '/^[[:space:]]*Include[[:space:]]*=/ { gsub(/[[:space:]]/, "", $2); print $2 }' /etc/pacman.conf; } | sort -u)
insecure=$(grep -HnE '^[[:space:]]*Server[[:space:]]*=[[:space:]]*(http|ftp)://' $files 2>/dev/null)
total=$(cat $files 2>/dev/null | grep -cE '^[[:space:]]*Server[[:space:]]*=')
echo "$total package mirrors configured."
[ -z "$insecure" ] && pass "Every mirror uses HTTPS."
echo "$insecure" | sed 's/^/Unencrypted: /'
fail
