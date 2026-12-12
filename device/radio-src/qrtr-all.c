#define _DEFAULT_SOURCE
#include <endian.h>
#include <errno.h>
#include <linux/qrtr.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int main(void)
{
    struct sockaddr_qrtr local = { .sq_family = AF_QIPCRTR };
    struct timeval timeout = { .tv_sec = 3 };
    struct qrtr_ctrl_pkt lookup = {
        .cmd = htole32(QRTR_TYPE_NEW_LOOKUP),
        .server.service = htole32(0),
    };
    socklen_t size = sizeof(local);
    int found = 0;
    int fd = socket(AF_QIPCRTR, SOCK_DGRAM | SOCK_CLOEXEC, 0);

    if (fd < 0 || getsockname(fd, (struct sockaddr *)&local, &size) < 0 ||
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        perror("QRTR socket");
        return 1;
    }

    local.sq_port = QRTR_PORT_CTRL;
    if (sendto(fd, &lookup, sizeof(lookup), 0, (struct sockaddr *)&local, size) < 0) {
        perror("QRTR lookup");
        close(fd);
        return 1;
    }

    for (;;) {
        struct qrtr_ctrl_pkt reply;
        ssize_t bytes = recv(fd, &reply, sizeof(reply), 0);

        if (bytes < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                perror("QRTR receive");
            break;
        }
        if (bytes != sizeof(reply) || le32toh(reply.cmd) != QRTR_TYPE_NEW_SERVER)
            continue;
        if (!reply.server.service && !reply.server.port)
            break;

        printf("service=0x%x instance=0x%x node=%u port=%u\n",
               le32toh(reply.server.service), le32toh(reply.server.instance),
               le32toh(reply.server.node), le32toh(reply.server.port));
        found = 1;
    }
    if (!found)
        puts("No QRTR services registered");
    close(fd);
    return found ? 0 : 2;
}
