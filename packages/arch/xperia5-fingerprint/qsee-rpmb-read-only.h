/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef X5_QSEE_RPMB_READ_ONLY_H
#define X5_QSEE_RPMB_READ_ONLY_H

#include <stddef.h>
#include <stdint.h>

#define X5_RPMB_LISTENER_ID 0x2000u
#define X5_RPMB_LISTENER_SIZE 20040u
#define X5_RPMB_FRAME_SIZE 512u

struct x5_rpmb_reader {
	uint32_t sectors;
	uint32_t frames_per_transfer;
	/* Relay a single read request and return exactly reply_frames frames. */
	int (*read_frames)(void *context, const uint8_t *request,
			   uint8_t *reply, size_t reply_frames);
	void *context;
};

struct x5_rpmb_writer {
	const struct x5_rpmb_reader *reader;
	int (*write_frames)(void *context, uint8_t *request,
			    uint8_t *reply, size_t request_frames);
};

int x5_rpmb_read_only_dispatch(const struct x5_rpmb_reader *reader,
			      uint8_t *buffer, size_t size);
int x5_rpmb_authenticated_dispatch(const struct x5_rpmb_writer *writer,
				  uint8_t *buffer, size_t size);

#endif
