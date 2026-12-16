. "$REKTIFY_LIB"
cmdline=" $(cat /proc/cmdline) "
bad=0
param() { [[ $cmdline == *" $1 "* ]]; }

# Each hardening option is on if the command line turns it on, or if the
# kernel was built with it on and the command line doesn't turn it off.
setting() {
    local label=$1 on=$2 off=$3 config=$4 how
    if param "$on"; then how="set on the command line"
    elif [ -n "$off" ] && param "$off"; then echo "[FAIL] $label is turned off by $off"; bad=1; return
    elif [ -n "$config" ] && kernel_config "$config"; then how="on by default in this kernel"
    else echo "[FAIL] $label is off (add $on)"; bad=1; return
    fi
    echo "[ok]   $label: $how"
}
setting "Zero memory on allocation" init_on_alloc=1 init_on_alloc=0 CONFIG_INIT_ON_ALLOC_DEFAULT_ON
setting "Zero memory when freed" init_on_free=1 init_on_free=0 CONFIG_INIT_ON_FREE_DEFAULT_ON
setting "Randomized kernel stack offset" randomize_kstack_offset=on randomize_kstack_offset=off CONFIG_RANDOMIZE_KSTACK_OFFSET_DEFAULT

if param slab_nomerge; then echo "[ok]   Separate slab caches: set on the command line"
elif param slab_merge; then echo "[FAIL] Separate slab caches: turned off by slab_merge"; bad=1
elif [ -r /proc/config.gz ] && ! kernel_config CONFIG_SLAB_MERGE_DEFAULT; then echo "[ok]   Separate slab caches: on by default in this kernel"
else echo "[FAIL] Separate slab caches: off (add slab_nomerge)"; bad=1; fi

shuffle=$(cat /sys/module/page_alloc/parameters/shuffle 2>/dev/null)
if param page_alloc.shuffle=1 || [ "$shuffle" = Y ]; then echo "[ok]   Page allocator randomization is on"
else echo "[FAIL] Page allocator randomization is off (add page_alloc.shuffle=1)"; bad=1; fi

[ $bad = 0 ] && pass || fail
