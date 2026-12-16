# lib.sh — shared by every check.sh, fix.sh, and revert.sh.
#
# A check reports through its exit code: 0 pass, 1 fail, 2 not applicable,
# 3 needs root to tell. Anything it prints is shown to the user as evidence,
# so print what was found, not just a verdict.

pass()           { [ $# -gt 0 ] && printf '%s\n' "$@"; exit 0; }
fail()           { [ $# -gt 0 ] && printf '%s\n' "$@"; exit 1; }
not_applicable() { [ $# -gt 0 ] && printf '%s\n' "$@"; exit 2; }

needs_root() {
    if [ "${REKTIFY_ROOT:-0}" != 1 ]; then
        echo "Run the audit with administrator rights to check this."
        exit 3
    fi
}

has()       { command -v "$1" >/dev/null 2>&1; }
installed() { pacman -Qq "$1" >/dev/null 2>&1; }

# Compares live kernel settings. Each argument is key=value or key>=value.
# Prints one line per setting and returns 1 if any is off.
check_sysctls() {
    local bad=0 spec key want have op
    for spec in "$@"; do
        if [[ $spec == *">="* ]]; then op=ge; key=${spec%%>=*}; want=${spec#*>=}
        else op=eq; key=${spec%%=*}; want=${spec#*=}; fi
        if ! have=$(sysctl -n "$key" 2>/dev/null); then
            echo "[skip] $key is not available on this kernel"
            continue
        fi
        if { [ $op = eq ] && [ "$have" = "$want" ]; } || { [ $op = ge ] && [ "$have" -ge "$want" ]; }; then
            echo "[ok]   $key = $have"
        else
            [ $op = ge ] && want=">= $want"
            echo "[FAIL] $key = $have (should be $want)"
            bad=1
        fi
    done
    return $bad
}

# Whether a kernel module can no longer be loaded (or doesn't exist at all).
module_disabled() {
    local out
    out=$(modprobe -n -v "$1" 2>&1) || return 0
    [[ $out == *"install /bin/false"* || $out == *"install /bin/true"* || $out == *"install /usr/bin/false"* || $out == *"install /usr/bin/true"* ]] \
        && ! lsmod | awk '{print $1}' | grep -qx "${1//-/_}"
}

check_modules_disabled() {
    local bad=0 m
    for m in "$@"; do
        if module_disabled "$m"; then echo "[ok]   $m cannot be loaded"
        else echo "[FAIL] $m can be loaded"; bad=1; fi
    done
    return $bad
}

# Whether the block device under a path sits on dm-crypt (LUKS).
on_encrypted_device() {
    local source
    source=$(findmnt -n -o SOURCE -T "$1" 2>/dev/null | sed 's/\[.*//')
    [ -n "$source" ] || return 1
    lsblk -s -n -o TYPE "$source" 2>/dev/null | grep -qx crypt && return 0
    device_is_crypt "$(block_name "$source")"
}

# The kernel's name (dm-0, nvme0n1p2) for a device path, including
# /dev/mapper names when the /dev node itself isn't visible.
block_name() {
    local path=$1 name f
    name=$(readlink -f "$path"); name=$(basename "${name:-$path}")
    if [ ! -e "/sys/class/block/$name" ] && [[ $path == /dev/mapper/* ]]; then
        for f in /sys/class/block/dm-*/dm/name; do
            [ "$(cat "$f" 2>/dev/null)" = "${path#/dev/mapper/}" ] && { basename "$(dirname "$(dirname "$f")")"; return; }
        done
    fi
    echo "$name"
}

# Walks a block device and the devices under it (LVM on LUKS, and so on) in
# sysfs looking for a dm-crypt mapping, for when lsblk can't resolve it.
device_is_crypt() {
    local dev=$1 slave
    [ -n "$dev" ] && [ -e "/sys/class/block/$dev" ] || return 1
    grep -q '^CRYPT-' "/sys/class/block/$dev/dm/uuid" 2>/dev/null && return 0
    for slave in /sys/class/block/"$dev"/slaves/*; do
        [ -e "$slave" ] && device_is_crypt "$(basename "$slave")" && return 0
    done
    return 1
}

# ---------------------------------------------------------------------------
# Fixes. Every change goes through these so `rektify-helper revert` can undo
# it: they record each file's previous state in $REKTIFY_BACKUP first.

require_backup() {
    [ -n "${REKTIFY_BACKUP:-}" ] || { echo "Fix helpers only run inside rektify-helper fix." >&2; exit 70; }
}

already_recorded() {
    [ -f "$REKTIFY_BACKUP/manifest" ] && cut -f2 "$REKTIFY_BACKUP/manifest" | grep -qxF -- "$1"
}

# Saves a copy of a file (or notes that it didn't exist yet).
backup_file() {
    require_backup
    local path=$1
    already_recorded "$path" && return 0
    if [ -e "$path" ] || [ -L "$path" ]; then
        mkdir -p "$REKTIFY_BACKUP/files$(dirname "$path")"
        cp -a -- "$path" "$REKTIFY_BACKUP/files$path"
        printf 'existed\t%s\n' "$path" >> "$REKTIFY_BACKUP/manifest"
    else
        printf 'absent\t%s\n' "$path" >> "$REKTIFY_BACKUP/manifest"
    fi
}

# Writes stdin to a file atomically: into a temp file beside it, then renamed
# over it, so a crash never leaves half a config behind.
install_file() {
    local path=$1 mode=${2:-0644} tmp
    backup_file "$path"
    mkdir -p "$(dirname "$path")"
    tmp=$(mktemp "$path.rektify.XXXXXX") || return 1
    cat > "$tmp"
    chmod "$mode" "$tmp"
    # Only root can chown; the test suite runs these helpers unprivileged.
    [ "$(id -u)" = 0 ] && chown root:root "$tmp"
    mv -f -- "$tmp" "$path"
    echo "Wrote $path"
}

# Sets "KEY<sep>VALUE" in a simple config file (login.defs, faillock.conf),
# replacing the first active line for KEY, dropping duplicates, or appending.
set_keyword() {
    local file=$1 key=$2 value=$3 sep=${4:- } mode
    mode=$(stat -c %a "$file")
    awk -v k="$key" -v v="$value" -v s="$sep" '
        { line = $0; sub(/^[ \t]+/, "", line) }
        line ~ ("^" k "([ \t=]|$)") { if (!done) { print k s v; done = 1 } ; next }
        { print }
        END { if (!done) print k s v }' "$file" | install_file "$file" "$mode"
    echo "Set $key to $value in $file"
}

# chmod/chown that remembers the old mode and owner.
set_mode() {
    require_backup
    local mode=$1 path=$2
    printf 'mode\t%s\t%s\t%s\n' "$path" "$(stat -c %a "$path")" "$(stat -c %U:%G "$path")" >> "$REKTIFY_BACKUP/manifest.modes"
    chmod "$mode" -- "$path" && echo "chmod $mode $path"
}

set_owner() {
    require_backup
    local owner=$1 path=$2
    printf 'mode\t%s\t%s\t%s\n' "$path" "$(stat -c %a "$path")" "$(stat -c %U:%G "$path")" >> "$REKTIFY_BACKUP/manifest.modes"
    chown "$owner" -- "$path" && echo "chown $owner $path"
}

# Writes a sysctl drop-in and loads it now.
install_sysctl() {
    local name=$1; shift
    printf '%s\n' "# Written by REKTify. Remove this file to undo (takes effect after reboot)." "$@" \
        | install_file "/etc/sysctl.d/$name"
    sysctl -q -p "/etc/sysctl.d/$name" && echo "Loaded /etc/sysctl.d/$name"
}

# Blocks kernel modules from loading via a modprobe drop-in.
install_module_block() {
    local name=$1 m; shift
    {
        echo "# Written by REKTify. Remove this file to allow these modules again."
        for m in "$@"; do echo "install $m /bin/false"; echo "blacklist $m"; done
    } | install_file "/etc/modprobe.d/$name"
}

# Appends kernel parameters to the KERNEL_CMDLINE[default] line of Limine's
# config (/etc/default/limine on Omarchy), skipping any already there. The
# caller runs limine-update afterwards.
limine_add_params() {
    local conf=$1 p add=; shift
    if ! grep -qE '^KERNEL_CMDLINE\[default\]\+?="' "$conf"; then
        echo "Could not find KERNEL_CMDLINE[default] in $conf."
        return 1
    fi
    for p in "$@"; do
        grep -E '^KERNEL_CMDLINE\[' "$conf" | grep -qE "[\" ]${p//./\\.}[\" ]" || add="$add $p"
    done
    if [ -z "$add" ]; then
        echo "$conf already has every parameter."
        return 0
    fi
    awk -v add="$add" '!done && /^KERNEL_CMDLINE\[default\]\+?="/ { sub(/"$/, add "\""); done = 1 } { print }' "$conf" \
        | install_file "$conf" "$(stat -c %a "$conf")"
    echo "Added kernel parameters:$add"
}

# Adds kernel parameters for Omarchy's Limine bootloader and rebuilds its
# boot entries. Takes effect after a reboot.
add_kernel_params() {
    local conf=/etc/default/limine
    if [ ! -f "$conf" ] || ! has limine-update; then
        echo "Automatic setup only supports Limine ($conf). Follow the manual steps for your bootloader."
        return 1
    fi
    limine_add_params "$conf" "$@" || return 1
    limine-update || return 1
    echo "The new kernel parameters take effect after a reboot."
}

# Whether the running kernel was built with an option (y or m), from
# /proc/config.gz. Returns 2 when the kernel doesn't publish its config.
kernel_config() {
    [ -r /proc/config.gz ] || return 2
    zgrep -qE "^$1=(y|m)$" /proc/config.gz
}

# Writes an sshd drop-in, validates the whole config, and reloads sshd.
install_sshd_dropin() {
    local name=$1; shift
    if ! grep -qE '^[[:space:]]*Include[[:space:]]+/etc/ssh/sshd_config\.d/\*\.conf' /etc/ssh/sshd_config; then
        echo "/etc/ssh/sshd_config does not include /etc/ssh/sshd_config.d/*.conf;"
        echo "add 'Include /etc/ssh/sshd_config.d/*.conf' as its first line, then try again."
        return 1
    fi
    printf '%s\n' "# Written by REKTify. Remove this file to undo." "$@" | install_file "/etc/ssh/sshd_config.d/$name"
    if ! sshd_run -t; then
        echo "sshd rejected the new configuration."
        return 1
    fi
    if systemctl is-active --quiet sshd.service; then
        systemctl reload sshd.service && echo "Reloaded sshd"
    fi
}

# Runs sshd to test or dump its configuration. sshd refuses to read its config
# at all until it has host keys, which are only generated when the server
# first starts, so on a machine that has never run it this lends sshd a
# throwaway key.
sshd_run() {
    local out code dir
    out=$(sshd "$@" 2>&1); code=$?
    if [ $code != 0 ] && [[ $out == *"no hostkeys available"* ]] && has ssh-keygen; then
        dir=$(mktemp -d)
        if ssh-keygen -q -t ed25519 -N '' -f "$dir/key" < /dev/null > /dev/null 2>&1; then
            out=$(sshd -h "$dir/key" "$@" 2>&1); code=$?
        fi
        rm -rf -- "$dir"
    fi
    [ -n "$out" ] && printf '%s\n' "$out"
    return $code
}

# Effective sshd setting (lowercase), as sshd itself resolves it.
sshd_value() {
    sshd_run -T 2>/dev/null | awk -v k="$1" 'tolower($1) == k { $1 = ""; sub(/^ /, ""); print tolower($0); exit }'
}

require_sshd() {
    [ -x /usr/bin/sshd ] || not_applicable "OpenSSH server is not installed."
}

# Whether a path is a regular file named by its canonical absolute path: no
# "..", no symlink anywhere along it, nothing but ordinary filename characters.
valid_system_path() {
    local p=$1
    [[ $p =~ ^/[A-Za-z0-9._+@/-]+$ ]] || return 1
    [[ $p == *//* || $p == */./* || $p == */../* || $p == */. || $p == */.. ]] && return 1
    [ -f "$p" ] && [ ! -L "$p" ] && [ "$(readlink -f -- "$p")" = "$p" ]
}

# Reinstalls a package at the version already installed: from pacman's cache,
# or from the mirrors when the sync database still has that exact version.
# Never `pacman -S` a newer version on its own; Arch doesn't support partial
# upgrades.
reinstall_same_version() {
    local pkg=$1 ver cache file
    ver=$(pacman -Q -- "$pkg" 2>/dev/null | awk '{ print $2 }')
    [ -n "$ver" ] || { echo "$pkg is not installed."; return 1; }
    for cache in $(pacman-conf CacheDir); do
        for file in "${cache%/}/$pkg-$ver-"*.pkg.tar.*; do
            [[ $file == *.sig ]] && continue
            [ -f "$file" ] || continue
            echo "Reinstalling $pkg $ver from $file"
            pacman -U --noconfirm -- "$file"
            return
        done
    done
    if [ "$(pacman -Si -- "$pkg" 2>/dev/null | awk -F': *' '/^Version/ { print $2; exit }')" = "$ver" ]; then
        echo "Reinstalling $pkg $ver from the mirrors"
        pacman -S --noconfirm -- "$pkg"
        return
    fi
    echo "$pkg $ver is no longer in the cache or on the mirrors. Upgrade the whole system first (PKGS-UPDATES), then restore."
    return 1
}

# Puts back what backup_file recorded, newest first, so a file touched twice
# ends up as it was before the first change.
restore_backup() {
    local dir=$1 kind path a b
    cat "$dir/manifest" "$dir/manifest.modes" 2>/dev/null | tac | while IFS=$'\t' read -r kind path a b; do
        case $kind in
            existed) cp -a --remove-destination -- "$dir/files$path" "$path" && echo "Restored $path" ;;
            absent)  rm -f -- "$path" && echo "Removed $path" ;;
            mode)    chmod "$a" -- "$path" && chown "$b" -- "$path" && echo "Restored mode $a $b on $path" ;;
        esac
    done
}
