. "$REKTIFY_LIB"
case $(awk -F': ' '/^vendor_id/ { print $2; exit }' /proc/cpuinfo) in
    GenuineIntel) pkg=intel-ucode ;;
    AuthenticAMD) pkg=amd-ucode ;;
    *) echo "Unknown CPU vendor."; exit 1 ;;
esac
pacman -S --needed --noconfirm "$pkg" || exit 1
if has limine-update; then limine-update || exit 1
elif has mkinitcpio; then mkinitcpio -P || exit 1
fi
echo "Installed $pkg. Reboot to load the new microcode."
