#!/bin/sh
# Build the stand-alone optiC arm64 BMP-sequence to MP4 encoder from the adjacent sources.
set -eu
src=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
out=$1
test -d "$out"
test ! -e "$out/x264"
test ! -e "$out/ffmpeg-8.0"
cd "$out"
export LC_ALL=C MACOSX_DEPLOYMENT_TARGET=12.0 ZERO_AR_DATE=1 SOURCE_DATE_EPOCH=1749399863
/usr/bin/tar xf "$src/x264-b35605a.tar.gz"
/usr/bin/tar xf "$src/ffmpeg-8.0.tar.xz"
root=$(pwd -P)
mkdir stage
(
    cd x264
    CC=/usr/bin/clang ./configure --prefix=/usr/local --enable-static --enable-pic \
        --disable-cli --disable-opencl --disable-avs --disable-lavf --disable-ffms \
        --disable-lsmash --bit-depth=8
    make -j4
    make DESTDIR="$root/stage" install-lib-static
)
export PKG_CONFIG_LIBDIR="$root/stage/usr/local/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$root/stage"
cd ffmpeg-8.0
./configure --cc=/usr/bin/clang --disable-autodetect --disable-network --disable-debug \
    --disable-doc --disable-shared --enable-static --disable-programs --enable-ffmpeg \
    --disable-avdevice --disable-everything --enable-gpl --enable-libx264 \
    --enable-encoder=libx264,mpeg4 --enable-decoder=bmp --enable-demuxer=image2 \
    --enable-muxer=mp4 --enable-protocol=file,pipe --enable-filter=scale,format \
    --disable-audiotoolbox --disable-videotoolbox --disable-securetransport
make -j4 ffmpeg
/usr/bin/strip -x ffmpeg
/usr/bin/codesign --force --sign - --timestamp=none ffmpeg
/usr/bin/shasum -a 256 ffmpeg
