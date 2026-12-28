#!/bin/sh
set -eu
base=$(CDPATH= cd "$(dirname "$0")" && pwd)
cd "$base/openpal4"
mkdir -p logs user state
exec >>logs/start.log 2>&1
date -u
helper="$PWD/runtime/vulkan.sh"
for path in pal4-linux-vulkan atomic_basic.vert.spv atomic_basic.frag.spv ui/manifest.json gamedata/database.cpk gamedata/script.cpk gamedata/PALActor.cpk gamedata/ui.cpk gamedata/PALWorld/q01.cpk gamedata/Music/p01-1.smp gamedata/VideoA.cpk gamedata/videob.cpk "$helper"; do
    [ -e "$path" ] || { echo "Missing $path"; exit 2; }
done
[ ! -e /run/peel-gpu ] || { echo "GPU busy"; exit 2; }
rt=$(sh "$helper" pick) || { echo "$rt"; exit 2; }
media="$PWD/runtime/media"
for lib in libavcodec.so.61 libavformat.so.61 libavutil.so.59 libswscale.so.8 libswresample.so.5; do
    [ -r "$media/$lib" ] || { echo "Missing $media/$lib"; exit 2; }
done
[ -r "$rt/lib/libmali.so.1" ] && [ -r "$rt/lib/libvulkan.so.1" ] || { echo "Incomplete Vulkan runtime"; exit 2; }
echo "OpenPAL4 runtime $rt $media"
gov=/sys/class/devfreq/fde60000.gpu/governor
before=$(cat "$gov")
child=
finish(){
    trap - EXIT
    trap '' HUP INT TERM
    if [ -n "$child" ]; then
        kill -TERM "$child" 2>/dev/null || true
        wait "$child" || true
    fi
    if [ "$(cat /run/peel-gpu 2>/dev/null || true)" = "$$" ]; then
        sh "$helper" restore || echo "Restore failed"
    fi
    if [ -d /sys/module/panfrost ] && [ ! -d /sys/module/mali_kbase ] && [ -c /dev/dri/renderD128 ] && [ "$(cat "$gov")" = "$before" ]; then
        echo "RESTORED panfrost governor=$before"
    else
        echo "CHECK RESTORE"; exit 3
    fi
}
trap finish EXIT
trap 'exit 143' HUP INT TERM
setsid sh "$helper" watch "$$" </dev/null >/dev/null 2>&1 &
sh "$helper" load "$rt" "$$"
[ -c /dev/mali0 ]
# RG DS device tree B=0 A=1 X=2 Y=3 for gameplay and pointer mode
export SDL_GAMECONTROLLERCONFIG='19009b4d4b4800000111000000010000,retrogame_joypad,a:b1,b:b0,x:b2,y:b3,back:b8,guide:b10,start:b9,leftstick:b11,rightstick:b12,leftshoulder:b4,rightshoulder:b5,dpup:b13,dpdown:b14,dpleft:b15,dpright:b16,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:b6,righttrigger:b7,crc:4d9b,'
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=alsa SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1
export PAL4_RGDS_PACE="${PAL4_RGDS_PACE:-1}"
export PAL4_RGDS_ASYNC="${PAL4_RGDS_ASYNC:-1}"
export PAL4_VULKAN_DFF_CULL_WORKER="${PAL4_VULKAN_DFF_CULL_WORKER:-0}"
if [ "${PAL4_RGDS_PERFORMANCE:-1}" = 1 ]; then
    export PAL4_RGDS_REDUCED_DETAIL=1
    export PAL4_RGDS_FOLIAGE="${PAL4_RGDS_FOLIAGE:-32}"
    export PAL4_RGDS_CUTOUT="${PAL4_RGDS_CUTOUT:-1}"
fi
export PAL4_LOW_MEMORY="${PAL4_LOW_MEMORY:-0}" MALLOC_ARENA_MAX=2 MALLOC_TRIM_THRESHOLD_=131072
export PAL4_RGDS_PANEL="${PAL4_RGDS_PANEL:-DSI-2}"
if [ "$PAL4_RGDS_PANEL" = DSI-2 ] && [ "${PAL4_RGDS_BOTTOM:-1}" = 1 ]; then
    for node in /sys/class/input/event*; do
        case "$(readlink -f "$node/device")" in
            *"${BANANA_TOUCH:-fe5e0000.i2c}"*)
                export PAL4_RGDS_TOUCH="/dev/input/${node##*/}"
                break ;;
        esac
    done
fi
# Share the RK817 output between SDL_mixer, OpenAL and movie playback.
# Keep BananaOS routing for Bluetooth and other non-speaker outputs.
if grep -q 'type banana_eq' /run/banana/asound.conf && [ -r "$PWD/config/alsa/asoundrc" ]; then
    export XDG_CONFIG_HOME="$PWD/config"
fi
export ALSOFT_DRIVERS=alsa
export XDG_DATA_HOME="$PWD/user" XDG_STATE_HOME="$PWD/state"
export VK_ICD_FILENAMES="$rt/lib/mali.json" VK_DRIVER_FILES="$rt/lib/mali.json"
LD_LIBRARY_PATH="$rt/lib:$media" ./pal4-linux-vulkan \
    --data "$PWD/gamedata" --rmlui-data "$PWD/ui" --logs "$PWD/logs" \
    --width 640 --height 480 --scene-samples 0 --no-shadows --audio-backend alsa "$@" &
child=$!
status=0
wait "$child" || status=$?
child=
echo "OpenPAL4 status=$status"
exit "$status"
