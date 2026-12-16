. "$REKTIFY_LIB"
backup_file /etc/shadow
for user in $(awk -F: '$2 == "" { print $1 }' /etc/shadow); do
    passwd -l "$user" || exit 1
done
