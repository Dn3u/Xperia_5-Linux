/* SPDX-License-Identifier: BSD-2-Clause */
#include "qsee-rpmb-read-only.h"

#include <errno.h>
#include <string.h>

/* Qualcomm RPMB listener ABI, with little-endian envelope and JEDEC frames. */
enum {
	CMD_INIT = 0x101,
	CMD_READ = 0x102,
	CMD_WRITE = 0x103,
	CMD_PARTITION = 0x104,
	TYPE_UFS_RPMB = 9,
	READ_HEADER_SIZE = 24,
	READ_REPLY_HEADER_SIZE = 20,
	FRAME_TYPE_OFFSET = 510,
	FRAME_READ_COUNTER = 2,
	FRAME_AUTH_WRITE = 3,
	FRAME_READ_DATA = 4,
	FRAME_AUTH_WRITE_RESPONSE = 0x300,
	FRAME_ADDRESS_OFFSET = 504,
	FRAME_COUNT_OFFSET = 506,
	FRAME_RESULT_OFFSET = 508,
	RPMB_BLOCKS_PER_SECTOR = 2,
	MAX_FRAMES = (X5_RPMB_LISTENER_SIZE - READ_REPLY_HEADER_SIZE) /
		     X5_RPMB_FRAME_SIZE,
};

static uint32_t get_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
	       (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void set_le32(uint8_t *p, uint32_t value)
{
	for (size_t i = 0; i < sizeof(value); i++)
		p[i] = (uint8_t)(value >> (8 * i));
}

static uint16_t get_be16(const uint8_t *p)
{
	return (uint16_t)p[0] << 8 | p[1];
}

static void reply_read(uint8_t *buffer, uint32_t version, int status,
		       uint32_t bytes)
{
	set_le32(buffer, CMD_READ);
	set_le32(buffer + 4, (uint32_t)status);
	set_le32(buffer + 8, bytes);
	set_le32(buffer + 12, READ_REPLY_HEADER_SIZE);
	set_le32(buffer + 16, version);
}

static int handle_read(const struct x5_rpmb_reader *reader, uint8_t *buffer)
{
	uint32_t frames = get_le32(buffer + 4);
	uint32_t bytes = get_le32(buffer + 8);
	uint32_t offset = get_le32(buffer + 12);
	uint32_t version = get_le32(buffer + 16);
	uint32_t limit = reader->frames_per_transfer;
	uint8_t requests[MAX_FRAMES][X5_RPMB_FRAME_SIZE];
	uint32_t count, remaining;
	uint8_t *reply = buffer + READ_REPLY_HEADER_SIZE;

	if (frames == 0 || frames > MAX_FRAMES || offset < READ_HEADER_SIZE ||
	    offset > X5_RPMB_LISTENER_SIZE || bytes > X5_RPMB_LISTENER_SIZE - offset)
		return -EINVAL;

	count = (frames - 1) / limit + 1;
	if (bytes != count * X5_RPMB_FRAME_SIZE)
		return -EINVAL;

	memcpy(requests, buffer + offset, bytes);
	for (uint32_t i = 0; i < count; i++) {
		uint32_t type = (uint32_t)requests[i][FRAME_TYPE_OFFSET] << 8 |
				requests[i][FRAME_TYPE_OFFSET + 1];

		if (type != FRAME_READ_DATA &&
		    !(type == FRAME_READ_COUNTER && frames == 1))
			return -EOPNOTSUPP;
	}

	remaining = frames;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t chunk = remaining < limit ? remaining : limit;
		int status = reader->read_frames(reader->context, requests[i],
						 reply, chunk);

		if (status) {
			memset(buffer + READ_REPLY_HEADER_SIZE, 0,
			       frames * X5_RPMB_FRAME_SIZE);
			reply_read(buffer, version, status < 0 ? status : -EIO, 0);
			return 0;
		}
		remaining -= chunk;
		reply += chunk * X5_RPMB_FRAME_SIZE;
	}

	reply_read(buffer, version, 0, frames * X5_RPMB_FRAME_SIZE);
	return 0;
}

int x5_rpmb_read_only_dispatch(const struct x5_rpmb_reader *reader,
			      uint8_t *buffer, size_t size)
{
	uint32_t version;

	if (!reader || !reader->read_frames || !reader->sectors ||
	    !reader->frames_per_transfer || !buffer || size < X5_RPMB_LISTENER_SIZE)
		return -EINVAL;

	switch (get_le32(buffer)) {
	case CMD_INIT:
		version = get_le32(buffer + 4);
		if (version != 1 && version != 2)
			return -EOPNOTSUPP;
		memset(buffer, 0, version == 1 ? 20 : 40);
		set_le32(buffer, CMD_INIT);
		set_le32(buffer + 4, version);
		set_le32(buffer + 12, reader->sectors);
		set_le32(buffer + 16, reader->frames_per_transfer);
		if (version == 2)
			set_le32(buffer + 20, TYPE_UFS_RPMB);
		return 0;
	case CMD_READ:
		return handle_read(reader, buffer);
	case CMD_PARTITION:
		/* No trusted partition table has been supplied to this listener. */
		set_le32(buffer + 4, UINT32_MAX);
		set_le32(buffer + 8, 0);
		set_le32(buffer + 12, 16);
		return 0;
	default:
		return -EOPNOTSUPP;
	}
}

int x5_rpmb_authenticated_dispatch(const struct x5_rpmb_writer *writer,
				  uint8_t *buffer, size_t size)
{
	const struct x5_rpmb_reader *reader;
	uint8_t reply[X5_RPMB_FRAME_SIZE] = { 0 };
	uint32_t frames, bytes, offset, batch;
	uint64_t capacity;
	uint8_t *request;
	int status = 0;

	if (!writer || !writer->reader || !buffer || size < X5_RPMB_LISTENER_SIZE)
		return -EINVAL;
	reader = writer->reader;
	if (get_le32(buffer) != CMD_WRITE)
		return x5_rpmb_read_only_dispatch(reader, buffer, size);
	if (!writer->write_frames)
		return -EOPNOTSUPP;

	size = X5_RPMB_LISTENER_SIZE;
	frames = get_le32(buffer + 4);
	bytes = get_le32(buffer + 8);
	offset = get_le32(buffer + 12);
	batch = get_le32(buffer + 20);
	capacity = (uint64_t)reader->sectors * RPMB_BLOCKS_PER_SECTOR;
	if (!frames || frames > MAX_FRAMES || !batch ||
	    batch > reader->frames_per_transfer || frames % batch ||
	    bytes != frames * X5_RPMB_FRAME_SIZE || offset < READ_HEADER_SIZE ||
	    offset > size || bytes > size - offset)
		return -EINVAL;
	request = buffer + offset;

	/* Validate every batch before submitting the first one. The keyed
	 * RPMB controller verifies the MAC and write counter of each request.
	 */
	for (uint32_t i = 0; i < frames; i += batch) {
		const uint8_t *first = request + i * X5_RPMB_FRAME_SIZE;
		uint32_t address = get_be16(first + FRAME_ADDRESS_OFFSET);

		if (address + batch > capacity)
			return -ERANGE;
		for (uint32_t j = 0; j < batch; j++) {
			const uint8_t *frame = first + j * X5_RPMB_FRAME_SIZE;

			if (get_be16(frame + FRAME_TYPE_OFFSET) != FRAME_AUTH_WRITE)
				return -EOPNOTSUPP;
			if (get_be16(frame + FRAME_COUNT_OFFSET) != batch ||
			    get_be16(frame + FRAME_ADDRESS_OFFSET) != address)
				return -EINVAL;
		}
	}

	for (uint32_t i = 0; i < frames; i += batch) {
		status = writer->write_frames(reader->context,
					     request + i * X5_RPMB_FRAME_SIZE,
					     reply, batch);
		if (status)
			break;
		if (get_be16(reply + FRAME_TYPE_OFFSET) != FRAME_AUTH_WRITE_RESPONSE) {
			status = -EBADMSG;
			break;
		}
		if (get_be16(reply + FRAME_RESULT_OFFSET))
			break;
	}

	memset(buffer + READ_REPLY_HEADER_SIZE, 0, X5_RPMB_FRAME_SIZE);
	if (!status)
		memcpy(buffer + READ_REPLY_HEADER_SIZE, reply, X5_RPMB_FRAME_SIZE);
	set_le32(buffer + 4, (uint32_t)status);
	set_le32(buffer + 8, status ? 0 : X5_RPMB_FRAME_SIZE);
	set_le32(buffer + 12, READ_REPLY_HEADER_SIZE);
	return 0;
}
