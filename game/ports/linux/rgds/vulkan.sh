#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Adapted from Peel 3DS v0.3.0 vulkan.sh for OpenPAL4 RG DS.
# Local driver only. Keep the common BananaOS GPU ownership marker.
own=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/vulkan
gpu=/sys/class/devfreq/fde60000.gpu
policy=/sys/devices/platform/fde60000.gpu/power_policy
modules=/sys/module
owner=/run/peel-gpu
kept=/run/peel-gpu-governor

restore() {
    if [ -d $modules/mali_kbase ]; then
        i=0
        while [ $i -lt 40 ] && [ -d $modules/mali_kbase ]; do
            rmmod mali_kbase 2>/dev/null
            [ -d $modules/mali_kbase ] || break
            sleep 0.25; i=$((i+1))
        done
    fi
    [ -d $modules/panfrost ] || modprobe panfrost || return 1
    if [ -f $kept ]; then cat $kept > $gpu/governor; rm -f $kept; fi
    rm -f $owner
}
# Start time of a process, so a reused PID is not taken for the launcher
born() { sed 's/.*) //' /proc/"$1"/stat 2>/dev/null | cut -d' ' -f20; }
mine() { [ "$(cat $owner 2>/dev/null)" = "$1" ]; }

case "${1:-}" in
pick)
    [ -d $modules/panfrost ] && [ -e $gpu/governor ] || { echo unexpected_gpu; exit 1; }
    kernel=$(uname -r); found='' seen=''
    for dir in $own/*/; do   # the last match wins
        dir=${dir%/}
        [ -r "$dir/mali_kbase.ko" ] && [ -r "$dir/lib/mali.json" ] || continue
        seen=1
        grep -aqF "vermagic=$kernel " "$dir/mali_kbase.ko" && found=$dir
    done
    if [ -z "$found" ]; then
        [ -n "$seen" ] && echo "No compatible GPU driver for $kernel" || echo no_driver
        exit 1
    fi
    [ -z "$(fuser /dev/dri/renderD* 2>/dev/null)" ] || { echo gpu_busy; exit 1; }
    echo "$found" ;;
load)
    echo "$3" > $owner
    cat $gpu/governor > $kept
    if ! rmmod panfrost || ! insmod "$2/mali_kbase.ko"; then restore; exit 1; fi
    # Arm's driver sleeps between frames otherwise, and waking it costs more than a frame can spare.
    echo performance > $gpu/governor
    # The module starts the GPU in the background. Without this file it could not, and no driver is left for OpenGL.
    i=0; while [ $i -lt 50 ] && [ ! -e $policy ]; do sleep 0.1; i=$((i+1)); done
    if [ ! -e $policy ] || ! echo always_on > $policy; then restore; exit 1; fi ;;
restore)
    restore ;;
watch)
    start=$(born "$2")
    while [ -n "$start" ] && [ "$(born "$2")" = "$start" ]; do sleep 0.5; done
    i=0
    while [ $i -lt 40 ] && mine "$2"; do
        users=$(fuser /dev/mali0 2>/dev/null)
        [ -n "$users" ] || break
        sleep 0.25; i=$((i+1))
    done
    ! mine "$2" || restore ;;
*) exit 2 ;;
esac
