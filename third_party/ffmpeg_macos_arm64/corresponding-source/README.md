# FFmpeg for optiC frame export

optiC invokes the separate FFmpeg executable to encode BMP sequences as MP4. This arm64 build includes the libx264 H.264 encoder and FFmpeg’s native MPEG-4 Part 2 encoder. FFmpeg and x264 are distributed under the GNU General Public License, version 2 or later. The license is in COPYING.GPLv2. Both upstream source archives include their authorship and copyright notices.

The complete corresponding sources, the build script and the license accompany the executable in Contents/Resources/ThirdParty/FFmpeg. FFmpeg 8.0 comes from https://ffmpeg.org/releases/ffmpeg-8.0.tar.xz. The x264 source archive was made with git archive from commit b35605ace3ddf7c1a5d67a2eb553f034aef41d55 of https://code.videolan.org/videolan/x264.git. Both source trees are unmodified.

On an Apple Silicon Mac with Xcode command-line tools and pkg-config, create an empty output directory and run sh rebuild.sh /absolute/path/to/that/directory from the directory containing these sources. The resulting executable is in ffmpeg-8.0/ffmpeg under the output directory. optiC packaging signs that executable for its distribution channel.

| File | SHA-256 |
| --- | --- |
| ffmpeg-8.0.tar.xz | b2751fccb6cc4c77708113cd78b561059b6fa904b24162fa0be2d60273d27b8e |
| x264-b35605a.tar.gz | 1f821a7d4af1b45de110ac90092f5963ec3cfe5bfd111fa3066ac0c09d03a738 |
| ffmpeg before optiC package signing | 8d50f94d0614da9a16ff84df0b673f7c956df066bed520f927d3464caa981a59 |
