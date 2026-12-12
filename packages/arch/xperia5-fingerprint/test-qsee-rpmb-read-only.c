/* SPDX-License-Identifier: BSD-2-Clause */
#include "qsee-rpmb-read-only.h"

#include <assert.h>
#include <errno.h>
#include <string.h>

struct fake_transport {
	size_t calls;
	size_t fail_on;
	uint8_t device_result;
};

static int fake_read(void *context, const uint8_t *request, uint8_t *reply,
		     size_t frames)
{
	struct fake_transport *fake = context;

	assert(request[510] == 0);
	assert(request[511] == 2 || request[511] == 4);
	assert(request[0] == fake->calls + 1);
	assert(frames == 1 || frames == 32);
	fake->calls++;
	memset(reply, request[0], frames * X5_RPMB_FRAME_SIZE);
	return fake->calls == fake->fail_on ? -EIO : 0;
}

static void make_read(uint8_t *buffer, uint8_t frames, uint8_t second_type)
{
	memset(buffer, 0, X5_RPMB_LISTENER_SIZE);
	buffer[0] = 2;
	buffer[1] = 1;
	buffer[4] = frames;
	buffer[9] = frames == 1 ? 2 : 4;
	buffer[12] = 24;
	buffer[16] = 2;
	buffer[24] = 1;
	buffer[24 + 511] = frames == 1 ? 2 : 4;
	buffer[24 + 512] = 2;
	buffer[24 + 512 + 511] = second_type;
}

static int fake_write(void *context, uint8_t *request, uint8_t *reply,
		      size_t frames)
{
	struct fake_transport *fake = context;

	assert(frames == 2);
	assert(request[511] == 3 && request[1023] == 3);
	fake->calls++;
	memset(reply, 0, X5_RPMB_FRAME_SIZE);
	reply[509] = fake->device_result;
	reply[510] = 3;
	return fake->calls == fake->fail_on ? -EIO : 0;
}

static void make_write(uint8_t *buffer)
{
	memset(buffer, 0, X5_RPMB_LISTENER_SIZE);
	buffer[0] = 3;
	buffer[1] = 1;
	buffer[4] = 4;
	buffer[9] = 8;
	buffer[12] = 24;
	buffer[20] = 2;
	for (size_t i = 0; i < 4; i++) {
		uint8_t *frame = buffer + 24 + i * X5_RPMB_FRAME_SIZE;

		frame[505] = (uint8_t)((i / 2) * 2);
		frame[507] = 2;
		frame[511] = 3;
	}
}

static void test_writes(const struct x5_rpmb_reader *reader)
{
	struct fake_transport *fake = reader->context;
	const struct x5_rpmb_writer writer = {
		.reader = reader,
		.write_frames = fake_write,
	};
	uint8_t buffer[X5_RPMB_LISTENER_SIZE];

	*fake = (struct fake_transport){0};
	make_write(buffer);
	assert(x5_rpmb_read_only_dispatch(reader, buffer, sizeof(buffer)) == -EOPNOTSUPP);
	buffer[24 + 3 * X5_RPMB_FRAME_SIZE + 511] = 1;
	assert(x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)) == -EOPNOTSUPP);
	assert(fake->calls == 0);

	make_write(buffer);
	buffer[12] = 4;
	assert(x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)) == -EINVAL);
	assert(fake->calls == 0);

	make_write(buffer);
	buffer[24 + 504] = 255;
	buffer[24 + 505] = 255;
	assert(x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)) == -ERANGE);
	assert(fake->calls == 0);

	make_write(buffer);
	assert(!x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)));
	assert(fake->calls == 2 && !buffer[4] && buffer[9] == 2 && buffer[20 + 510] == 3);

	make_write(buffer);
	*fake = (struct fake_transport){.device_result = 2};
	assert(!x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)));
	assert(fake->calls == 1 && !buffer[4] && buffer[20 + 509] == 2);

	make_write(buffer);
	*fake = (struct fake_transport){.fail_on = 1};
	assert(!x5_rpmb_authenticated_dispatch(&writer, buffer, sizeof(buffer)));
	assert(fake->calls == 1 && buffer[4] == (uint8_t)-EIO && !buffer[9] && !buffer[20 + 510]);
}

int main(void)
{
	uint8_t buffer[X5_RPMB_LISTENER_SIZE] = {1, 1, 0, 0, 2};
	struct fake_transport fake = {0};
	struct x5_rpmb_reader reader = {
		.sectors = 32768,
		.frames_per_transfer = 32,
		.read_frames = fake_read,
		.context = &fake,
	};

	assert(x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer) - 1) == -EINVAL);
	assert(!x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)));
	assert(buffer[13] == 128 && buffer[16] == 32 && buffer[20] == 9);
	assert(fake.calls == 0);

	make_read(buffer, 1, 0);
	assert(!x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)));
	assert(fake.calls == 1 && buffer[4] == 0 && buffer[9] == 2 && buffer[20] == 1);

	fake.calls = 0;
	make_read(buffer, 33, 3);
	assert(x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)) == -EOPNOTSUPP);
	assert(fake.calls == 0);

	make_read(buffer, 33, 4);
	buffer[15] = 0xff;
	assert(x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)) == -EINVAL);
	assert(fake.calls == 0);

	make_read(buffer, 33, 4);
	buffer[0] = 3;
	assert(x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)) == -EOPNOTSUPP);
	assert(fake.calls == 0);

	make_read(buffer, 33, 4);
	assert(!x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)));
	assert(fake.calls == 2 && buffer[4] == 0 && buffer[9] == 66);
	assert(buffer[20] == 1 && buffer[20 + 32 * X5_RPMB_FRAME_SIZE] == 2);

	fake.calls = 0;
	fake.fail_on = 2;
	make_read(buffer, 33, 4);
	assert(!x5_rpmb_read_only_dispatch(&reader, buffer, sizeof(buffer)));
	assert(fake.calls == 2 && buffer[4] == (uint8_t)-EIO && buffer[9] == 0);
	for (size_t i = 20; i < 20 + 33 * X5_RPMB_FRAME_SIZE; i++)
		assert(buffer[i] == 0);

	test_writes(&reader);
	return 0;
}
