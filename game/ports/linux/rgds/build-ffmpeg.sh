#!/usr/bin/env bash
set -e
# Run under Git Bash with MSYS make and Zig 0.13 on PATH.
# Extract ffmpeg-7.1.2.tar.xz beside this script first.
cd "$(dirname "$0")"
cd ffmpeg-7.1.2
make -v
bash configure --prefix="$PWD/../ff" --target-os=linux --arch=aarch64 --enable-cross-compile --cc="zig cc -target aarch64-linux-gnu.2.28 -fno-sanitize=undefined" --host-cc="zig cc" --ar="zig ar" --ranlib="zig ranlib" --nm="true" --strip="true" --disable-autodetect --disable-programs --disable-doc --disable-network --disable-everything --enable-shared --disable-static --enable-pic --disable-avdevice --disable-avfilter --enable-swscale --enable-swresample --enable-demuxer=bink --enable-decoder=bink,binkaudio_dct,binkaudio_rdft --disable-debug --disable-stripping --disable-asm
# Zig glibc exposes the legacy sysctl symbol without sys/sysctl.h.
sed -i 's/^#define HAVE_SYSCTL 1$/#define HAVE_SYSCTL 0/' config.h
make -j8
make install