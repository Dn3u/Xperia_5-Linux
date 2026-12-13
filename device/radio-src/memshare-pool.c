#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include <libqrtr.h>

#define HEAP_SIZE 0x500000U
#define HEAP_ALIGNMENT 0x200000U
#define HEAP_WINDOW_START UINT64_C(0xa8800000)
#define HEAP_WINDOW_END UINT64_C(0xbc800000)
#define MEMSHARE_SERVICE 0x34
#define MEMSHARE_ALLOC 0x22
#define MEMSHARE_QUERY 0x24
#define QMI_HEADER_SIZE 7

static uint16_t read_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static uint32_t read_le32(const uint8_t *value)
{
    return read_le16(value) | ((uint32_t)read_le16(value + 2) << 16);
}

static void write_le32(uint8_t *value, uint32_t number)
{
    for (unsigned int i = 0; i < 4; i++)
        value[i] = (uint8_t)(number >> (8 * i));
}

static int read_attribute(const char *path, uint64_t *value)
{
    FILE *file = fopen(path, "re");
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

static int initialize_heap(uint64_t *address)
{
    uint64_t size;
    if (read_attribute("/sys/class/rmtfs/qcom_rmtfs_mem2/phys_addr", address) ||
        read_attribute("/sys/class/rmtfs/qcom_rmtfs_mem2/size", &size))
        return -1;

    if (size != HEAP_SIZE || *address < HEAP_WINDOW_START ||
        *address > HEAP_WINDOW_END - HEAP_SIZE || *address % HEAP_ALIGNMENT) {
        fprintf(stderr, "Unexpected reserved memshare region\n");
        return -1;
    }

    int fd = open("/dev/qcom_rmtfs_mem2", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("/dev/qcom_rmtfs_mem2");
        return -1;
    }

    static const uint8_t zeroes[4096];
    for (off_t offset = 0; offset < HEAP_SIZE; offset += sizeof(zeroes)) {
        if (pwrite(fd, zeroes, sizeof(zeroes), offset) != sizeof(zeroes)) {
            perror("Initialise memshare region");
            close(fd);
            return -1;
        }
    }

    uint8_t last;
    int result = pread(fd, &last, 1, HEAP_SIZE - 1) == 1 && last == 0 ? 0 : -1;
    close(fd);
    return result;
}

static int read_fields(const uint8_t *message, size_t length, uint32_t *fields, uint32_t *present)
{
    *present = 0;
    for (size_t offset = QMI_HEADER_SIZE; offset < length;) {
        if (length - offset < 3)
            return -1;

        uint8_t type = message[offset];
        uint16_t bytes = read_le16(message + offset + 1);
        offset += 3;
        if (bytes > length - offset)
            return -1;

        if (type < 32) {
            if (*present & (UINT32_C(1) << type))
                return -1;
            if (bytes == 4) {
                *present |= UINT32_C(1) << type;
                fields[type] = read_le32(message + offset);
            }
        }
        offset += bytes;
    }
    return 0;
}

static void process_request(int fd, uint32_t node, uint32_t port, const uint8_t *packet,
                            size_t length, uint64_t address)
{
    uint32_t fields[32] = { 0 };
    uint32_t present;
    if (read_fields(packet, length, fields, &present) < 0)
        return;

    uint16_t message = read_le16(packet + 3);
    uint8_t response[37] = {
        QMI_RESPONSE, packet[1], packet[2], packet[3], packet[4], 7, 0,
        0x02, 4, 0, QMI_RESULT_FAILURE_V01, 0, QMI_ERR_NOT_SUPPORTED_V01, 0,
    };

    if (message == MEMSHARE_QUERY && (present & (1U << 1)) &&
        fields[0x10] == 0 && fields[1] <= 2) {
        uint32_t size = fields[1] == 1 ? HEAP_SIZE : 0;
        response[5] = 14;
        response[10] = QMI_RESULT_SUCCESS_V01;
        response[12] = QMI_ERR_NONE_V01;
        response[14] = 0x10;
        response[15] = 4;
        write_le32(response + 17, size);
        fprintf(stderr, "memshare size client=%u size=%u\n", fields[1], size);
    }

    if (message == MEMSHARE_ALLOC) {
        uint32_t requested = fields[1];
        uint32_t client = fields[2];
        uint32_t processor = fields[3];
        uint32_t alignment = fields[0x11];

        fprintf(stderr, "memshare allocate client=%u processor=%u bytes=%u alignment=%u\n",
                client, processor, requested, alignment);
        response[12] = QMI_ERR_NO_MEMORY_V01;
        if ((present & 0x1e) == 0x1e && client == 1 && processor == 0 &&
            requested > 0 && requested <= HEAP_SIZE && alignment <= 11) {
            response[5] = 30;
            response[10] = QMI_RESULT_SUCCESS_V01;
            response[12] = QMI_ERR_NONE_V01;
            response[14] = 0x10;
            response[15] = 4;
            write_le32(response + 17, fields[4]);
            response[21] = 0x11;
            response[22] = 13;
            response[24] = 1;
            write_le32(response + 25, (uint32_t)address);
            write_le32(response + 29, (uint32_t)(address >> 32));
            write_le32(response + 33, HEAP_SIZE);
        }
    }

    if (qrtr_sendto(fd, node, port, response, QMI_HEADER_SIZE + response[5]) == 0 &&
        message == MEMSHARE_ALLOC && response[10] == QMI_RESULT_SUCCESS_V01)
        fprintf(stderr, "memshare provided only the dedicated %u-byte region\n", HEAP_SIZE);
}

int main(void)
{
    uint64_t address;
    if (initialize_heap(&address) < 0)
        return 1;

    int fd = qrtr_open(0);
    if (fd < 0)
        return 1;

    if (qrtr_publish(fd, MEMSHARE_SERVICE, 1, 1) < 0) {
        qrtr_close(fd);
        return 1;
    }

    for (;;) {
        uint8_t packet[4096];
        uint32_t node, port;
        int ready = qrtr_poll(fd, 1000);
        if (ready == 0 || (ready < 0 && errno == EINTR))
            continue;
        if (ready < 0)
            break;

        int received = qrtr_recvfrom(fd, packet, sizeof(packet), &node, &port);
        if (received < 0 && (errno == EAGAIN || errno == EINTR))
            continue;
        if (received < 0)
            break;
        if (node != 0 || port == QRTR_PORT_CTRL || received < QMI_HEADER_SIZE ||
            packet[0] != QMI_REQUEST ||
            read_le16(packet + 5) != (unsigned int)received - QMI_HEADER_SIZE)
            continue;
        process_request(fd, node, port, packet, (size_t)received, address);
    }

    qrtr_close(fd);
    return 1;
}
