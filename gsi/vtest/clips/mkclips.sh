#!/bin/sh
# Makes the decode test clips (10 s of 1080p30 test pattern per codec) that
# apptest/build.sh packs into vtest.apk. Needs ffmpeg with libx264, libx265
# and libvpx. usage: sh mkclips.sh
set -eu
cd "$(dirname "$0")"
SRC="-f lavfi -i testsrc2=size=1920x1080:rate=30:duration=10 -pix_fmt yuv420p"
ffmpeg -v error -y $SRC -c:v libx264 -profile:v high -b:v 6M avc1080.mp4
ffmpeg -v error -y $SRC -c:v libx265 -b:v 5M -x265-params log-level=error hevc1080.mp4
ffmpeg -v error -y $SRC -c:v libvpx-vp9 -b:v 4M -row-mt 1 vp91080.webm
ffmpeg -v error -y $SRC -c:v libvpx -b:v 4M vp81080.webm
ls -l *.mp4 *.webm
