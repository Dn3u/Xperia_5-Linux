// SPDX-License-Identifier: GPL-2.0
#define _GNU_SOURCE
#include <errno.h>
#include <libqrtr.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const struct {
    uint32_t id;
    const char *name;
} services[] = {
    { 0xe3, "TA" },
    { 0xe4, "MiscTA" },
    { 0xe6, "modem-log" },
};

enum {
    MISCTA_GET_SIZE = 1,
    MISCTA_READ = 2,
    MISCTA_UNAVAILABLE = 1,
};

static int modem_log_request(const uint8_t *payload, size_t size)
{
    unsigned int fields = 0;

    while (size >= 3) {
        unsigned int tag = payload[0];
        size_t length = payload[1] | (payload[2] << 8);
        size -= 3;
        payload += 3;
        if (length > size)
            return 0;
        if (tag == 1 && length == 4)
            fields |= 1;
        if (tag == 2 && length == 4)
            fields |= 2;
        if (tag == 3 && length)
            fields |= 4;
        payload += length;
        size -= length;
    }
    return !size && fields == 7;
}

int main(int argc, char **argv)
{
    int report_unavailable =
        (argc == 2 && !strcmp(argv[1], "--report-unavailable"));
    if (argc != 1 && !report_unavailable)
        return 2;

    enum { service_count = sizeof(services) / sizeof(services[0]) };
    struct pollfd ports[service_count] = { 0 };

    setvbuf(stdout, NULL, _IOLBF, 0);
    for (unsigned int i = 0; i < service_count; i++) {
        ports[i].fd = qrtr_open(0);
        if (ports[i].fd < 0 || qrtr_publish(ports[i].fd, services[i].id, 1, 0) < 0) {
            perror("Publish Sony startup service");
            return 1;
        }
        ports[i].events = POLLIN;
        printf("Listening: %s service=0x%x raw-instance=0x1\n", services[i].name, services[i].id);
    }

    for (;;) {
        int ready = poll(ports, service_count, -1);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready < 0) {
            perror("Poll Sony startup services");
            return 1;
        }

        for (unsigned int i = 0; i < service_count; i++) {
            uint8_t header[0x543 + 7];
            uint32_t node, port;

            if (ports[i].revents & (POLLERR | POLLHUP | POLLNVAL))
                return 1;
            if (!(ports[i].revents & POLLIN))
                continue;

            size_t capacity = services[i].id == 0xe6 ? sizeof(header) : 15;
            int received = qrtr_recvfrom(ports[i].fd, header, capacity, &node, &port);
            if (received < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            if (received < 0) {
                perror("Read Sony startup service header");
                return 1;
            }
            if (received >= 7 && port != QRTR_PORT_CTRL) {
                unsigned int message = header[3] | (header[4] << 8);
                unsigned int length = header[5] | (header[6] << 8);

                printf("Sony startup service 0x%x: peer=%u:%u type=0x%x msg=0x%x declared_length=%u\n",
                       services[i].id, node, port, header[0], message, length);
                if (services[i].id == 0xe6 && node == 0 && header[0] == 0 &&
                    message == 1 && (unsigned int)received == length + 7 &&
                    modem_log_request(header + 7, length)) {
                    const char perso[] = "MMGSDI_PERSO_EVT";
                    const char ready[] = "MMGSDI_SUBSCRIPTION_READY_EVT";
                    const uint8_t response[] = {
                        2, header[1], header[2], 1, 0, 7, 0,
                        1, 4, 0, 0, 0, 0, 0,
                    };
                    if (memmem(header + 7, length, perso, sizeof(perso) - 1))
                        puts("Modem SIM log: MMGSDI_PERSO_EVT");
                    if (memmem(header + 7, length, ready, sizeof(ready) - 1))
                        puts("Modem SIM log: MMGSDI_SUBSCRIPTION_READY_EVT");
                    if (qrtr_sendto(ports[i].fd, node, port, response, sizeof(response)) < 0) {
                        perror("Acknowledge modem log");
                        return 1;
                    }
                    puts("Modem log acknowledged");
                    continue;
                }
                if (services[i].id != 0xe4 || node != 0 || header[0] != 0)
                    continue;

                const char *operation;
                uint8_t status = MISCTA_UNAVAILABLE;
                if ((message == MISCTA_READ || message == MISCTA_GET_SIZE) && length == 7 &&
                    received == 14 && header[7] == 1 && header[8] == 4 &&
                    header[9] == 0) {
                    uint32_t unit = (uint32_t)header[10] |
                                    ((uint32_t)header[11] << 8) |
                                    ((uint32_t)header[12] << 16) |
                                    ((uint32_t)header[13] << 24);
                    operation = message == MISCTA_READ ? "read" : "size";
                    printf("MiscTA %s unit=%u (selector only)\n", operation, unit);
                } else if (message == 3 || message == 4 || message == 5) {
                    operation = "write or flush";
                } else {
                    continue;
                }

                if (!report_unavailable)
                    continue;

                /* Supply no identifier or storage data. */
                uint8_t response[] = {
                    2, header[1], header[2], header[3], header[4], 7, 0,
                    1, 4, 0, status, 0, 0, 0,
                };
                if (qrtr_sendto(ports[i].fd, node, port,
                                response, sizeof(response)) < 0) {
                    perror("Send MiscTA unavailable response");
                    return 1;
                }
                printf("MiscTA %s error=%u sent to %u:%u\n", operation, status, node, port);
            }
        }
    }
}
