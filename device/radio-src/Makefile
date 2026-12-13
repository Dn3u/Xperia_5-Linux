# SPDX-License-Identifier: GPL-2.0-only
CFLAGS ?= -O2 -Wall
OUT ?= build
HELPERS := qrtr-all pool-watchdog memshare-pool observe-sony-services tqftpserv-all rmtfs-readback

.PHONY: all
all: $(addprefix $(OUT)/,$(HELPERS))

$(OUT):
	mkdir -p "$@"

$(OUT)/qrtr-all: qrtr-all.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o "$@" $<

$(OUT)/pool-watchdog: pool-watchdog.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o "$@" $<

$(OUT)/memshare-pool: memshare-pool.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o "$@" $< -lqrtr

$(OUT)/observe-sony-services: observe-sony-services.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o "$@" $< -lqrtr

TFTP_SRC := $(addprefix tqftpserv/,tqftpserv.c translate.c xz-decompress.c zstd-decompress.c)
$(OUT)/tqftpserv-all: $(TFTP_SRC) $(wildcard tqftpserv/*.h) | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -DHAVE_XZ -DHAVE_ZSTD -o "$@" $(TFTP_SRC) -lqrtr -llzma -lzstd

RMTFS_SRC := $(addprefix rmtfs/,rmtfs-readback.c qmi_rmtfs.c rproc.c sharedmem.c storage.c util.c)
$(OUT)/rmtfs-readback: $(RMTFS_SRC) $(wildcard rmtfs/*.h) | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o "$@" $(RMTFS_SRC) -lqrtr -ludev -pthread
