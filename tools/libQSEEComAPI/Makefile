# Open libQSEEComAPI: Qualcomm's QSEECom client API on /dev/qseecom (this
# repository's kernel driver: the downstream ioctl ABI, DMA-BUF heap buffers).
#
#   make            for Linux (musl or glibc): libQSEEComAPI.so
#   make bionic     for Android libraries loaded through libhybris, built
#                   without the NDK (bionic-compat.h declares what it uses)
#
# With the Android NDK, build QSEEComAPI.c as usual (it logs to logcat then):
#   aarch64-linux-android28-clang -shared -fPIC -o libQSEEComAPI.so QSEEComAPI.c -llog
CC ?= cc
CFLAGS ?= -O2 -Wall
SONAME = -Wl,-soname,libQSEEComAPI.so

all: libQSEEComAPI.so

libQSEEComAPI.so: QSEEComAPI.c QSEEComAPI.h
	$(CC) $(CFLAGS) -fPIC -shared $(SONAME) -o $@ QSEEComAPI.c

bionic: bionic/libQSEEComAPI.so

bionic/libQSEEComAPI.so: QSEEComAPI.c QSEEComAPI.h bionic-compat.h
	mkdir -p bionic
	: > bionic/empty.c
	$(CC) -shared -nostdlib -Wl,-soname,libc.so -o bionic/stub-libc.so bionic/empty.c
	$(CC) -shared -nostdlib -Wl,-soname,liblog.so -o bionic/stub-liblog.so bionic/empty.c
	$(CC) -O2 -Wall -fPIC -shared -DQSEECOM_BIONIC -nostdinc -isystem bionic-inc -I. \
		-ffreestanding -fno-stack-protector -nostdlib $(SONAME) \
		-Wl,--allow-shlib-undefined -o $@ QSEEComAPI.c \
		-Wl,--no-as-needed bionic/stub-liblog.so bionic/stub-libc.so

clean:
	rm -rf libQSEEComAPI.so bionic

.PHONY: all bionic clean
