. "$REKTIFY_LIB"
bash "$(dirname "$0")/find.sh" | while read -r kind path; do
    if [ "$kind" = file ]; then set_mode o-w "$path"; else set_mode +t "$path"; fi
done
