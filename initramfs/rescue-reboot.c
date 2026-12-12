// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <linux/reboot.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    unsigned int operation = LINUX_REBOOT_CMD_RESTART;
    const char *reason = NULL;

    if (argc == 2) {
        if (!strcmp(argv[1], "fastboot") || !strcmp(argv[1], "bootloader"))
            reason = "bootloader";
        else if (!strcmp(argv[1], "edl"))
            reason = "edl";
        else if (!strcmp(argv[1], "poweroff"))
            operation = LINUX_REBOOT_CMD_POWER_OFF;
        else if (!strcmp(argv[1], "--help")) {
            puts("Usage: reboot [fastboot|edl|poweroff]\n"
                 "  reboot           Restart normally\n"
                 "  reboot fastboot  Restart into bootloader fastboot\n"
                 "  reboot edl       Request Qualcomm Emergency Download mode\n"
                 "  reboot poweroff  Shut down the device\n"
                 "  reboot --help    Show this help");
            return 0;
        } else if (strcmp(argv[1], "-f")) {
            fputs("Usage: reboot [fastboot|edl|poweroff]\n", stderr);
            return 2;
        }
    } else if (argc != 1) {
        fputs("Usage: reboot [fastboot|edl|poweroff]\n", stderr);
        return 2;
    }

    if (reason)
        operation = LINUX_REBOOT_CMD_RESTART2;
    sync();
    syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, operation, reason);
    perror("reboot");
    return 1;
}
