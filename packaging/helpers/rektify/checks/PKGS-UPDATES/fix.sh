. "$REKTIFY_LIB"
# A full upgrade can't be undone file by file, so snapshot / first when
# snapper is set up for it (Omarchy's Limine boot menu lists these snapshots).
if has snapper && snapper -c root list >/dev/null 2>&1; then
    snapper -c root create -c number -d "REKTify: before system upgrade" \
        && echo "Took a snapper snapshot of / first; boot it from the Limine menu to roll back."
else
    echo "snapper isn't set up for /, so no snapshot was taken."
fi
# Arch only supports upgrading everything together; never single packages.
pacman -Syu --noconfirm
