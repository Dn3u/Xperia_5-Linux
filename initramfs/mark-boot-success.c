// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/fs.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define ENTRY_SIZE 128
#define ACTIVE (UINT64_C(1) << 50)
#define SUCCESS (UINT64_C(1) << 54)
#define UNBOOTABLE (UINT64_C(1) << 55)

struct gpt {
    uint8_t header[4096];
    uint8_t *entries;
    uint64_t table;
    size_t header_size, entry_bytes;
};

static uint64_t get(const uint8_t *buf, size_t width)
{
    uint64_t v = 0;
    for (size_t i = 0; i < width; i++)
        v |= (uint64_t)buf[i] << (8 * i);
    return v;
}

static void put(uint8_t *buf, size_t width, uint64_t v)
{
    for (size_t i = 0; i < width; i++)
        buf[i] = v >> (8 * i);
}

static uint32_t crc(const uint8_t *buf, size_t count)
{
    uint32_t value = UINT32_MAX;
    for (size_t i = 0; i < count; i++) {
        value ^= buf[i];
        for (int bit = 0; bit < 8; bit++)
            value = (value >> 1) ^ (value & 1 ? UINT32_C(0xedb88320) : 0);
    }
    return value ^ UINT32_MAX;
}

static bool read_gpt(int fd, unsigned sector, uint64_t lba, uint64_t last,
                     struct gpt *g)
{
    uint8_t *h = g->header;
    if (pread(fd, h, sector, lba * sector) != sector ||
        memcmp(h, "EFI PART", 8) || get(h + 8, 4) != 0x10000)
        return false;

    g->header_size = get(h + 12, 4);
    uint32_t checksum = get(h + 16, 4);
    uint64_t first = get(h + 40, 8), end = get(h + 48, 8);
    g->table = get(h + 72, 8);
    uint32_t count = get(h + 80, 4);

    if (g->header_size < 92 || g->header_size > sector || get(h + 24, 8) != lba ||
        get(h + 32, 8) != (lba == 1 ? last : 1) || first <= 1 || first > end ||
        end >= last || count < 2 || count > 4096 || get(h + 84, 4) != ENTRY_SIZE)
        return false;
    put(h + 16, 4, 0);
    if (crc(h, g->header_size) != checksum)
        return false;

    g->entry_bytes = count * ENTRY_SIZE;
    size_t sectors = (g->entry_bytes + sector - 1) / sector;
    if (lba == 1 ? (g->table <= 1 || g->table > first || sectors > first - g->table)
                 : (g->table <= end || g->table > last || sectors > last - g->table))
        return false;

    size_t bytes = sectors * sector;
    g->entries = malloc(bytes);
    return g->entries && pread(fd, g->entries, bytes, g->table * sector) == (ssize_t)bytes &&
           crc(g->entries, g->entry_bytes) == get(h + 88, 4);
}

static bool write_success(int fd, unsigned sector, uint64_t lba, struct gpt *g,
                          size_t offset, uint64_t attrs)
{
    put(g->entries + offset, 8, attrs | SUCCESS);
    put(g->header + 88, 4, crc(g->entries, g->entry_bytes));
    put(g->header + 16, 4, crc(g->header, g->header_size));
    size_t start = offset / sector * sector;
    return pwrite(fd, g->entries + start, sector, g->table * sector + start) == sector &&
           pwrite(fd, g->header, sector, lba * sector) == sector && fsync(fd) == 0;
}

static int flag_slot(int fd, unsigned sector, uint64_t size, char reported)
{
    if ((sector != 512 && sector != 4096) || size % sector || size / sector < 8)
        return 1;
    uint64_t last = size / sector - 1;
    struct gpt primary = {0}, backup = {0};
    int ret = 1;
    if (!read_gpt(fd, sector, 1, last, &primary) || !read_gpt(fd, sector, last, last, &backup) ||
        primary.entry_bytes != backup.entry_bytes || memcmp(primary.header + 40, backup.header + 40, 32) ||
        memcmp(primary.entries, backup.entries, primary.entry_bytes)) {
        fprintf(stderr, "Primary and backup GPT must both be valid and agree\n");
        goto out;
    }

    static const uint8_t name[2][14] = {
        {'b', 0, 'o', 0, 'o', 0, 't', 0, '_', 0, 'a', 0, 0, 0},
        {'b', 0, 'o', 0, 'o', 0, 't', 0, '_', 0, 'b', 0, 0, 0},
    };
    size_t offset[2] = {SIZE_MAX, SIZE_MAX};
    for (size_t i = 0; i < primary.entry_bytes; i += ENTRY_SIZE) {
        const uint8_t *entry = primary.entries + i;
        if (!(get(entry, 8) || get(entry + 8, 8)))
            continue;
        for (int slot = 0; slot < 2; slot++) {
            if (memcmp(entry + 56, name[slot], sizeof(name[slot])))
                continue;
            if (offset[slot] != SIZE_MAX)
                goto out;
            offset[slot] = i + 48;
        }
    }
    if (offset[0] == SIZE_MAX || offset[1] == SIZE_MAX)
        goto out;
    uint64_t a = get(primary.entries + offset[0], 8), b = get(primary.entries + offset[1], 8);
    int slot = !!(b & ACTIVE);
    uint64_t attrs = slot ? b : a;
    if (!((a ^ b) & ACTIVE) || (attrs & UNBOOTABLE) || (reported && reported != 'a' + slot)) {
        fprintf(stderr, "Active boot slot is ambiguous or disagrees with the bootloader\n");
        goto out;
    }
    if (!(attrs & SUCCESS)) {
        if (!write_success(fd, sector, last, &backup, offset[slot], attrs) ||
            !write_success(fd, sector, 1, &primary, offset[slot], attrs))
            goto out;
        struct gpt checked = {0};
        bool verified = read_gpt(fd, sector, 1, last, &checked) &&
                        checked.entry_bytes == primary.entry_bytes &&
                        !memcmp(checked.entries, primary.entries, primary.entry_bytes);
        free(checked.entries);
        checked = (struct gpt){0};
        verified = verified && read_gpt(fd, sector, last, last, &checked) &&
                   checked.entry_bytes == backup.entry_bytes &&
                   !memcmp(checked.entries, backup.entries, backup.entry_bytes);
        free(checked.entries);
        if (!verified)
            goto out;
    }

    printf("Slot %c boot successful: yes\n", 'A' + slot);
    ret = 0;
out:
    free(primary.entries);
    free(backup.entries);
    return ret;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "") && strcmp(argv[2], "_a") && strcmp(argv[2], "_b")))
        return 1;
    char reported = argv[2][0] ? argv[2][1] : 0;
    int fd = open(argv[1], O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return 1;
    unsigned sector;
    uint64_t size;
    int ret = 1;
    if (flock(fd, LOCK_EX | LOCK_NB) == 0 && ioctl(fd, BLKSSZGET, &sector) == 0 &&
        ioctl(fd, BLKGETSIZE64, &size) == 0)
        ret = flag_slot(fd, sector, size, reported);
    close(fd);
    return ret;
}
