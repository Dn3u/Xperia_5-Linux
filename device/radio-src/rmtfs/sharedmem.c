#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "rmtfs.h"

struct rmtfs_mem {
	uint64_t address;
	uint64_t size;
	int fd;
};


static int read_hex(const char *path, uint64_t *value)
{
    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return -1;
    }
    int count = fscanf(file, "%" SCNx64, value);
    fclose(file);
    if (count != 1) {
        fprintf(stderr, "Invalid hexadecimal value in %s\n", path);
        return -1;
    }
    return 0;
}

struct rmtfs_mem *rmtfs_mem_open(void)
{
    struct rmtfs_mem *memory = calloc(1, sizeof(*memory));
    if (!memory)
        return NULL;

    if (read_hex("/sys/class/rmtfs/qcom_rmtfs_mem1/phys_addr", &memory->address) ||
        read_hex("/sys/class/rmtfs/qcom_rmtfs_mem1/size", &memory->size)) {
        free(memory);
        return NULL;
    }

    memory->fd = open("/dev/qcom_rmtfs_mem1", O_RDWR | O_CLOEXEC);
    if (memory->fd < 0) {
        perror("/dev/qcom_rmtfs_mem1");
        free(memory);
        return NULL;
    }
    return memory;
}

int64_t rmtfs_mem_alloc(struct rmtfs_mem *rmem, size_t alloc_size)
{
	if (alloc_size > rmem->size) {
		fprintf(stderr,
			"[RMTFS] rmtfs shared memory not large enough for allocation request 0x%zx vs %" PRIu64 "\n",
			alloc_size, rmem->size);
		return -EINVAL;
	}

	return rmem->address;
}

void rmtfs_mem_free(struct rmtfs_mem *rmem)
{
}

static int rmtfs_mem_offset(struct rmtfs_mem *rmem, unsigned long phys_address,
                            ssize_t length, off_t *offset)
{
    if (length < 0 || phys_address < rmem->address)
        return -EINVAL;

    uint64_t relative = phys_address - rmem->address;
    if (relative > rmem->size || (uint64_t)length > rmem->size - relative)
        return -EINVAL;

    *offset = relative;
    return 0;
}

ssize_t rmtfs_mem_read(struct rmtfs_mem *rmem, unsigned long phys_address, void *buf, ssize_t len)
{
    off_t offset;
    int result = rmtfs_mem_offset(rmem, phys_address, len, &offset);
    if (result < 0)
        return result;

    return pread(rmem->fd, buf, len, offset);
}

ssize_t rmtfs_mem_write(struct rmtfs_mem *rmem, unsigned long phys_address, const void *buf, ssize_t len)
{
    off_t offset;
    int result = rmtfs_mem_offset(rmem, phys_address, len, &offset);
    if (result < 0)
        return result;

    return pwrite(rmem->fd, buf, len, offset);
}

void rmtfs_mem_close(struct rmtfs_mem *rmem)
{
	close(rmem->fd);

	free(rmem);
}
