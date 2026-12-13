// SPDX-License-Identifier: GPL-2.0-only
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum { HOLD_MS = 2000, RECOVERY_HOLD_MS = 250, RECOVERY_SAMPLE_MS = 25 };
enum key_mode { INITIAL_HOLD, WAIT_FOR_HOLD, WAIT_FOR_SHORT_PRESS };

static int64_t now_ms(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return -1;
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int key_state(int fd, unsigned int code)
{
    unsigned char keys[(KEY_MAX + 8) / 8] = { 0 };

    if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) < 0)
        return -1;
    return !!(keys[code / 8] & (1 << (code % 8)));
}

static int recovery_chord(const char *volume_path, const char *power_path)
{
    const struct timespec delay = { .tv_nsec = RECOVERY_SAMPLE_MS * 1000000L };
    int volume = open(volume_path, O_RDONLY | O_CLOEXEC);
    int power = open(power_path, O_RDONLY | O_CLOEXEC);
    int result = 2;

    if (volume < 0 || power < 0)
        goto close_devices;

    for (int elapsed = 0; ; elapsed += RECOVERY_SAMPLE_MS) {
        int volume_down = key_state(volume, KEY_VOLUMEDOWN);
        int power_down = key_state(power, KEY_POWER);

        if (volume_down < 0 || power_down < 0)
            break;
        if (!volume_down || !power_down) {
            result = 1;
            break;
        }
        if (elapsed >= RECOVERY_HOLD_MS) {
            result = 0;
            break;
        }
        if (nanosleep(&delay, NULL) < 0)
            break;
    }

close_devices:
    if (power >= 0)
        close(power);
    if (volume >= 0)
        close(volume);
    return result;
}

static void report_key_activity(const char *state)
{
    puts(state);
    fflush(stdout);
}

static int wait_for_key(int fd, enum key_mode mode)
{
    struct pollfd input = { .fd = fd, .events = POLLIN };
    bool short_press = mode == WAIT_FOR_SHORT_PRESS;
    bool initially_down = mode == INITIAL_HOLD;
    bool report_activity = mode == WAIT_FOR_HOLD;
    int down = key_state(fd, KEY_POWER);
    int64_t now = now_ms();
    int64_t pressed = down == 1 && !short_press ? now : -1;
    bool dropped = false;

    if (down < 0 || now < 0)
        return 2;
    if (initially_down && !down)
        return 1;
    if (report_activity && down)
        report_key_activity("press");

    for (;;) {
        int delay = -1;
        int ready;

        if (!short_press && pressed >= 0) {
            delay = (int)(HOLD_MS - (now - pressed));
            if (delay < 0)
                delay = 0;
        }
        ready = poll(&input, 1, delay);

        if ((ready < 0 && errno != EINTR) ||
                (input.revents & (POLLERR | POLLHUP | POLLNVAL)))
            return 2;
        if (ready > 0) {
            struct input_event event;
            ssize_t n = read(fd, &event, sizeof(event));

            if (n != sizeof(event)) {
                if (n >= 0 || (errno != EAGAIN && errno != EINTR))
                    return 2;
            } else if (event.type == EV_SYN && event.code == SYN_DROPPED) {
                dropped = true;
                pressed = -1;
                if (report_activity)
                    report_key_activity("release");
            } else if (dropped && event.type == EV_SYN && event.code == SYN_REPORT) {
                down = key_state(fd, KEY_POWER);
                if (down < 0)
                    return 2;
                pressed = down && !short_press ? now_ms() : -1;
                dropped = false;
                if (initially_down && !down)
                    return 1;
                if (report_activity && down)
                    report_key_activity("press");
            } else if (!dropped && event.type == EV_KEY && event.code == KEY_POWER) {
                if (event.value == 0) {
                    if (initially_down)
                        return 1;
                    if (short_press && pressed >= 0) {
                        now = now_ms();
                        if (now < 0)
                            return 2;
                        if (now - pressed < HOLD_MS)
                            return 0;
                    }
                    pressed = -1;
                    if (report_activity)
                        report_key_activity("release");
                } else if (event.value == 1) {
                    pressed = now_ms();
                    if (report_activity)
                        report_key_activity("press");
                }
            }
        }

        now = now_ms();
        if (now < 0)
            return 2;
        if (!short_press && pressed >= 0 && now - pressed >= HOLD_MS) {
            down = key_state(fd, KEY_POWER);
            if (down < 0)
                return 2;
            if (down) {
                if (!initially_down)
                    report_key_activity("held");
                return 0;
            }
            if (initially_down)
                return 1;
            pressed = -1;
            report_key_activity("release");
        }
    }
}

int main(int argc, char **argv)
{
    enum key_mode mode;
    int fd, result;

    if (argc == 4 && !strcmp(argv[2], "recovery"))
        return recovery_chord(argv[1], argv[3]);
    if (argc != 3) {
        fprintf(stderr, "Usage: %s /dev/input/eventN initial|wait|short\n"
                        "       %s /dev/volume-event recovery /dev/power-event\n", argv[0], argv[0]);
        return 2;
    }
    if (!strcmp(argv[2], "initial"))
        mode = INITIAL_HOLD;
    else if (!strcmp(argv[2], "wait"))
        mode = WAIT_FOR_HOLD;
    else if (!strcmp(argv[2], "short"))
        mode = WAIT_FOR_SHORT_PRESS;
    else
        return 2;
    fd = open(argv[1], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return 2;
    /* The charging screen and rescue console each own the key while active. */
    if (mode != INITIAL_HOLD && ioctl(fd, EVIOCGRAB, 1) < 0) {
        perror("EVIOCGRAB");
        close(fd);
        return 2;
    }
    result = wait_for_key(fd, mode);
    close(fd);
    return result;
}
