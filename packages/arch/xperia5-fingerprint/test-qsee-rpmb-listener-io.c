/* SPDX-License-Identifier: BSD-2-Clause */
#include <assert.h>
#include <stdarg.h>

#define main listener_main
#include "qsee-rpmb-read-only-listener.c"
#undef main

/* The linker redirects the external ioctl call to the wrapper below. */
static volatile unsigned int ioctl_calls;
static volatile int fail_out;
#ifdef X5_COMBINED_LISTENER
static volatile bool write_test;
#endif

int __wrap_ioctl(int fd, unsigned long request, ...)
{
	struct sg_io_v4 *io;
	const uint8_t *cdb;
	const uint8_t *frame;
	va_list args;

	assert(fd == 7 && request == SG_IO);
	va_start(args, request);
	io = va_arg(args, struct sg_io_v4 *);
	va_end(args);
	cdb = (const uint8_t *)(uintptr_t)io->request;
	assert(io->guard == 'Q' && io->request_len == 12);
	assert(cdb[1] == 0xec && cdb[2] == 0 && cdb[3] == 1);
#ifdef X5_COMBINED_LISTENER
	if (write_test) {
		const unsigned int phase = ioctl_calls++;
		unsigned int length = phase == 0 ? 1024 : 512;

		assert(cdb[6] == 0 && cdb[7] == 0 && cdb[8] == length / 256 && cdb[9] == 0);
		if (phase < 2) {
			assert(cdb[0] == 0xb5 && io->dout_xfer_len == length);
			frame = (const uint8_t *)(uintptr_t)io->dout_xferp;
			assert(!frame[510] && frame[511] == (phase == 0 ? 3 : 5));
			if (fail_out && phase == 1)
				io->device_status = 2;
		} else {
			assert(phase == 2 && cdb[0] == 0xa2 && io->din_xfer_len == length);
			uint8_t *response = (void *)(uintptr_t)io->din_xferp;

			response[510] = 3;
		}
		return 0;
	}
#endif
	assert(cdb[6] == 0 && cdb[7] == 0 && cdb[8] == 2 && cdb[9] == 0);

	if (ioctl_calls++ == 0) {
		assert(cdb[0] == 0xb5);
		assert(io->dout_xfer_len == X5_RPMB_FRAME_SIZE && !io->din_xfer_len);
		frame = (const uint8_t *)(uintptr_t)io->dout_xferp;
		assert(!frame[510] && frame[511] == 2);
		if (fail_out)
			io->device_status = 2;
	} else {
		assert(cdb[0] == 0xa2);
		assert(io->din_xfer_len == X5_RPMB_FRAME_SIZE && !io->dout_xfer_len);
		memset((void *)(uintptr_t)io->din_xferp, 42, X5_RPMB_FRAME_SIZE);
	}
	return 0;
}

int main(void)
{
	int fd = 7;
	uint8_t frame[X5_RPMB_FRAME_SIZE] = {[511] = 3};
	uint8_t reply[X5_RPMB_FRAME_SIZE] = {0};

	reader.frames_per_transfer = 32;
	assert(read_frames(&fd, frame, reply, 1) == -EINVAL);
	assert(ioctl_calls == 0);
	frame[511] = 2;
	assert(read_frames(&fd, frame, reply, 2) == -EINVAL);
	assert(ioctl_calls == 0);
	assert(!read_frames(&fd, frame, reply, 1));
	assert(ioctl_calls == 2 && reply[0] == 42);
	ioctl_calls = 0;
	fail_out = 1;
	assert(read_frames(&fd, frame, reply, 1) == -EIO);
	assert(ioctl_calls == 1);
#ifdef X5_COMBINED_LISTENER
	uint8_t signed_request[2 * X5_RPMB_FRAME_SIZE] = {[511] = 3, [1023] = 3};

	write_test = true;
	fail_out = 0;
	ioctl_calls = 0;
	assert(!write_frames(&fd, signed_request, reply, 2));
	assert(ioctl_calls == 3 && reply[510] == 3);

	fail_out = 1;
	ioctl_calls = 0;
	assert(write_frames(&fd, signed_request, reply, 2) == -EIO);
	assert(ioctl_calls == 2);
#endif
	return 0;
}
