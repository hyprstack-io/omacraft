#!/bin/bash
# Tests for REKTify's root helper and its fix library, run unprivileged. Fixes get
# a scratch directory, so nothing outside it is touched.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
export REKTIFY_LIB=$ROOT/packaging/helpers/rektify/lib.sh
failures=0
ok()   { echo "ok    $1"; }
bad()  { echo "FAIL  $1"; failures=$((failures + 1)); }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# Each case runs in a subshell because the library's verdict helpers exit.
fixture() {
    rm -rf "$work"/*
    mkdir -p "$work/etc" "$work/backup"
    printf 'UMASK\t\t022\n#UMASK 077\nPASS_MAX_DAYS\t99999\nUMASK 002\n' > "$work/etc/login.defs"
    export REKTIFY_BACKUP=$work/backup
}

fixture
( . "$REKTIFY_LIB"; set_keyword "$work/etc/login.defs" UMASK 027 "		" ) > /dev/null
check "set_keyword replaces the active line" "grep -qx \$'UMASK\t\t027' '$work/etc/login.defs'"
check "set_keyword drops duplicate active lines" "[ \$(grep -c '^UMASK' '$work/etc/login.defs') = 1 ]"
check "set_keyword leaves comments alone" "grep -qx '#UMASK 077' '$work/etc/login.defs'"
( . "$REKTIFY_LIB"; set_keyword "$work/etc/login.defs" ENCRYPT_METHOD YESCRYPT ) > /dev/null
check "set_keyword appends a missing key" "grep -qx 'ENCRYPT_METHOD YESCRYPT' '$work/etc/login.defs'"
( . "$REKTIFY_LIB"; restore_backup "$REKTIFY_BACKUP" ) > /dev/null
check "restoring after two edits gives back the original" \
    "[ \"\$(cat '$work/etc/login.defs')\" = \"\$(printf 'UMASK\t\t022\n#UMASK 077\nPASS_MAX_DAYS\t99999\nUMASK 002')\" ]"

fixture
( . "$REKTIFY_LIB"; echo hello | install_file "$work/etc/new.conf" 0640 ) > /dev/null
check "install_file writes with the mode asked for" "[ \"\$(stat -c %a '$work/etc/new.conf')\" = 640 ]"
( . "$REKTIFY_LIB"; restore_backup "$REKTIFY_BACKUP" ) > /dev/null
check "restoring removes a file the fix created" "[ ! -e '$work/etc/new.conf' ]"
check "install_file leaves no temp files behind" "[ -z \"\$(ls '$work/etc' | grep rektify)\" ]"

fixture
chmod 666 "$work/etc/login.defs"
( . "$REKTIFY_LIB"; set_mode o-w "$work/etc/login.defs"; set_mode 600 "$work/etc/login.defs" ) > /dev/null
check "set_mode changes the mode" "[ \"\$(stat -c %a '$work/etc/login.defs')\" = 600 ]"
( . "$REKTIFY_LIB"; restore_backup "$REKTIFY_BACKUP" ) > /dev/null 2>&1
check "restoring modes goes back to the first recorded one" "[ \"\$(stat -c %a '$work/etc/login.defs')\" = 666 ]"

fixture
printf '# comment\nKERNEL_CMDLINE[default]+="root=/dev/mapper/root rw quiet"\nKERNEL_CMDLINE[fallback]+="rw"\n' > "$work/etc/limine"
( . "$REKTIFY_LIB"; limine_add_params "$work/etc/limine" quiet iommu.strict=1 init_on_free=1 ) > /dev/null
check "limine_add_params appends only missing parameters" \
    "grep -qx 'KERNEL_CMDLINE\[default\]+=\"root=/dev/mapper/root rw quiet iommu.strict=1 init_on_free=1\"' '$work/etc/limine'"
check "limine_add_params leaves other entries alone" "grep -qx 'KERNEL_CMDLINE\[fallback\]+=\"rw\"' '$work/etc/limine'"
( . "$REKTIFY_LIB"; limine_add_params "$work/etc/limine" iommu.strict=1 ) > /dev/null
check "limine_add_params does not repeat a parameter" "[ \$(grep -o 'iommu.strict=1' '$work/etc/limine' | wc -l) = 1 ]"
( . "$REKTIFY_LIB"; limine_add_params "$work/etc/limine" iommuXstrict=1 ) > /dev/null
check "limine_add_params treats dots literally" "grep -q 'iommuXstrict=1' '$work/etc/limine'"
( . "$REKTIFY_LIB"; restore_backup "$REKTIFY_BACKUP" ) > /dev/null
check "restoring gives back the original command line" "grep -qx 'KERNEL_CMDLINE\[default\]+=\"root=/dev/mapper/root rw quiet\"' '$work/etc/limine'"
printf 'TIMEOUT=5\n' > "$work/etc/limine"
( . "$REKTIFY_LIB"; limine_add_params "$work/etc/limine" quiet ) > /dev/null
check "limine_add_params fails without a default command line" "[ \$? = 1 ] && grep -qx 'TIMEOUT=5' '$work/etc/limine'"

unset REKTIFY_BACKUP
( . "$REKTIFY_LIB"; echo x | install_file "$work/etc/other" ) > /dev/null 2>&1
check "fix helpers refuse to run outside a fix" "[ \$? = 70 ] && [ ! -e '$work/etc/other' ]"

# sshd won't read its config before it has host keys; the library lends it one.
if command -v ssh-keygen > /dev/null; then
    mkdir -p "$work/bin"
    cat > "$work/bin/sshd" <<'EOF'
#!/bin/bash
[[ " $* " == *" -h "* ]] || { echo "sshd: no hostkeys available -- exiting." >&2; exit 1; }
echo "PermitRootLogin no"
EOF
    chmod +x "$work/bin/sshd"
    value=$(PATH=$work/bin:$PATH; . "$REKTIFY_LIB"; sshd_value permitrootlogin)
    check "sshd_value works on a machine without SSH host keys" "[ '$value' = no ]"
    ( PATH=$work/bin:$PATH; . "$REKTIFY_LIB"; sshd_run -t ) > /dev/null
    check "sshd config validates without SSH host keys" "[ \$? = 0 ]"
fi

out=$("$ROOT/packaging/helpers/rektify/rektify-helper" fix KRNL-PTRACE)
check "fix refuses without root" "echo \"\$out\" | grep -q '^@@ERROR'"
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" audit '../../etc')
check "audit rejects IDs that aren't check names" "echo \"\$out\" | grep -q '^@@ERROR Unknown check'"

mkdir -p "$work/real"; echo x > "$work/real/file"; ln -s "$work/real" "$work/link"; ln -s "$work/real/file" "$work/real/sym"
for p in "$work/real/file"; do
    check "valid_system_path accepts $p" "( . \"\$REKTIFY_LIB\"; valid_system_path '$p' )"
done
for p in relative/file "$work/real/../real/file" "$work//real/file" "$work/link/file" "$work/real/sym" "$work/real" "$work/real/fi le" "$work/real/missing"; do
    check "valid_system_path rejects $p" "! ( . \"\$REKTIFY_LIB\"; valid_system_path '$p' )"
done
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" restore-file /etc/../etc/passwd)
check "restore-file rejects paths that aren't canonical" "echo \"\$out\" | grep -q '^@@ERROR Not a file'"
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" restore-file /usr/bin/bash)
check "restore-file refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Restoring files needs administrator'"

# rkhunter: the log parser, and the commands that need root.
cat > "$work/rk.log" <<'LOG'
[09:13:50] Running Rootkit Hunter version 1.4.6 on host
[09:13:56]   /usr/bin/egrep                                  [ Warning ]
[09:13:56] Warning: The command '/usr/bin/egrep' has been replaced by a script: /usr/bin/egrep: POSIX shell script
[09:13:57] Warning: The file properties have changed:
[09:13:57]          File: /usr/bin/ls
[09:13:57]          Current hash: aaaa
[09:13:58] Info: Starting test name 'filesystem'
[09:14:10] Warning: Hidden file found: /etc/.updated: ASCII text
LOG
out=$(bash -c 'source <(sed -n "/^rkhunter_warnings()/,/^}/p" "$1"); rkhunter_warnings "$2"' _ "$ROOT/packaging/helpers/rektify/rektify-helper" "$work/rk.log")
check "rkhunter_warnings finds every warning" "[ \$(echo \"\$out\" | grep -c '^W ') = 3 ]"
check "rkhunter_warnings keeps the indented details" "echo \"\$out\" | grep -qx '+ File: /usr/bin/ls'"
check "rkhunter_warnings drops the progress lines" "! echo \"\$out\" | grep -q '\[ Warning \]'"
check "rkhunter_warnings drops the timestamps" "! echo \"\$out\" | grep -q '^. \['"
if command -v rkhunter > /dev/null; then
    out=$("$ROOT/packaging/helpers/rektify/rektify-helper" rkhunter)
    check "rkhunter refuses without root" "echo \"\$out\" | grep -q '^@@ERROR rkhunter needs administrator'"
    out=$("$ROOT/packaging/helpers/rektify/rektify-helper" rkhunter-baseline)
    check "rkhunter-baseline refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Updating rkhunter'"
else
    out=$("$ROOT/packaging/helpers/rektify/rektify-helper" rkhunter)
    check "rkhunter reports when it isn't installed" "echo \"\$out\" | grep -qx '@@RKHUNTER missing'"
fi
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" install-rkhunter)
check "install-rkhunter refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Installing needs administrator'"

# Network commands: the GUI only ever picks from fixed choices.
for args in "capture 'eth0;id' all 10" "capture lo all '10;id'" "capture lo 'tcp or 1' 10" "capture lo all 9" "capture ../x all 10" "install-tool bash"; do
    out=$(eval "\"$ROOT/packaging/helpers/rektify/rektify-helper\" $args")
    check "helper refuses: $args" "echo \"\$out\" | grep -q '^@@ERROR'"
done
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" firewall)
check "firewall refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Reading the firewall needs administrator'"
out=$("$ROOT/packaging/helpers/rektify/rektify-helper" listeners)
check "listeners refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Seeing every process'"
if command -v tcpdump > /dev/null; then
    out=$("$ROOT/packaging/helpers/rektify/rektify-helper" capture lo all 10)
    check "capture refuses without root" "echo \"\$out\" | grep -q '^@@ERROR Capturing packets needs administrator'"
else
    out=$("$ROOT/packaging/helpers/rektify/rektify-helper" capture lo all 10)
    check "capture reports when tcpdump is missing" "echo \"\$out\" | grep -qx '@@CAPTURE missing'"
fi

# The Wazuh kit ships to everyone, so it must not carry anyone's secrets.
kit=$ROOT/packaging/wazuh
check "the Wazuh kit has no password hashes" "! grep -rqE '\\\$2[aby]\\\$[0-9]{2}\\\$' '$kit'"
check "the Wazuh kit has none of Wazuh's demo passwords" "! grep -rqE 'MyS3cr37P450r|SecretPassword|PASSWORD=kibanaserver' '$kit/docker-compose.yml' '$kit/config'"
check "every indexer user's hash is a placeholder" "[ \$(grep -c '@HASH_' '$kit/config/wazuh_indexer/internal_users.yml.in') = 6 ]"
check "the dashboard's API password is a placeholder" "grep -q '@API_PASSWORD@' '$kit/config/wazuh_dashboard/wazuh.yml.in'"
check "no home directory is baked into the agent config" "! grep -q '/home/' '$kit/config/wazuh_cluster/agent.conf.in'"
check "every published Wazuh port is loopback-only" "! grep -E '^\s+- \"[0-9]+:' '$kit/docker-compose.yml' | grep -q ."
check "omacraft-wazuh prints its usage" "'$ROOT/bin/omacraft-wazuh' | grep -q 'omacraft-wazuh connect'"
check "omacraft-wazuh rejects unknown commands" "! '$ROOT/bin/omacraft-wazuh' frobnicate > /dev/null"

# Every check must finish with one of the four defined results, even when it
# can't see everything as an unprivileged user.
out=$(timeout 600 "$ROOT/packaging/helpers/rektify/rektify-helper" audit)
total=$(echo "$out" | sed -n 's/^@@REKTIFY 1 root=[01] total=\([0-9]*\)$/\1/p')
results=$(echo "$out" | grep -c '^@@RESULT ')
check "audit reports every check ($results of $total)" "[ -n '$total' ] && [ '$results' = '$total' ]"
broken=$(echo "$out" | awk '/^@@RESULT/ && $3 > 3 { print $2 " exited " $3 }')
check "no check errors out${broken:+ ($broken)}" "[ -z '$broken' ]"
for meta in "$ROOT"/packaging/helpers/rektify/checks/*/meta.json; do
    python3 -I -c 'import json,sys; m=json.load(open(sys.argv[1])); assert m["title"] and m["severity"] in ("critical","high","medium","low","info") and m["remediation"]' "$meta" 2>/dev/null \
        || bad "metadata is complete: $meta"
done
ok "every meta.json has a title, severity, and remediation steps"

# Network defence and privacy: fixed choices only, and root only.
for args in "ids-enable 'wlan0;id'" "ids-enable ../../etc" "ids-enable lo" "ids-enable nosuchif0" \
            "tor-enable ../x" "tor-enable 'client;id'" "tor-enable relay" \
            "mac-random yes" "mac-random 'stable;id'" "undo all" "undo '../x'" "install-tool tor-browser-bundle"; do
    out=$(eval "\"$ROOT/packaging/helpers/rektify/rektify-helper\" $args")
    check "helper refuses: $args" "echo \"\$out\" | grep -q '^@@ERROR'"
done
if [ "$(id -u)" != 0 ]; then
    for args in "ids-disable" "ids-update-rules" "tor-enable client" "tor-disable" "mac-random stable" "undo tor" "ids-prestart"; do
        out=$("$ROOT/packaging/helpers/rektify/rektify-helper" $args)
        check "$args refuses without root" "echo \"\$out\" | grep -q '^@@ERROR'"
    done
fi
# ini_set writes one key in one [section], leaving the rest alone.
printf '[General]\nEnableNetworkConfiguration=true\n\n[Network]\nNameResolvingService=systemd\n' > "$work/main.conf"
( export REKTIFY_BACKUP=$work/backup; mkdir -p "$REKTIFY_BACKUP"; . "$REKTIFY_LIB"
  source <(sed -n '/^ini_set()/,/^}/p' "$ROOT/packaging/helpers/rektify/rektify-helper")
  ini_set "$work/main.conf" General AddressRandomization network ) > /dev/null
check "ini_set adds the key inside its section" \
    "awk '/^\\[General\\]/{g=1;next} /^\\[/{g=0} g && /^AddressRandomization=network$/{f=1} END{exit !f}' '$work/main.conf'"
check "ini_set keeps the other section" "grep -qx 'NameResolvingService=systemd' '$work/main.conf'"
( export REKTIFY_BACKUP=$work/backup2; mkdir -p "$REKTIFY_BACKUP"; . "$REKTIFY_LIB"
  source <(sed -n '/^ini_set()/,/^}/p' "$ROOT/packaging/helpers/rektify/rektify-helper")
  ini_set "$work/main.conf" General AddressRandomization disabled ) > /dev/null
check "ini_set replaces rather than duplicates" "[ \$(grep -c '^AddressRandomization=' '$work/main.conf') = 1 ] && grep -qx 'AddressRandomization=disabled' '$work/main.conf'"

[ $failures = 0 ] && echo "All helper tests passed." || { echo "$failures helper test(s) failed."; exit 1; }
