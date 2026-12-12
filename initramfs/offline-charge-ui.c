// SPDX-License-Identifier: GPL-2.0-only
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct surface {
    uint32_t *pixels;
    int width, height, pitch;
    struct fb_var_screeninfo format;
};

/* A small glyph set keeps the early boot interface independent of a font stack. */
static const char glyph_names[] = "0123456789%ABCDEFGHILNOPRSTUW- ";
static const uint8_t glyphs[][7] = {
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},{25,25,2,4,8,19,19},
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,14},
    {17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{16,16,16,16,16,16,31},
    {17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,21,21,27,17},
    {0,0,0,31,0,0,0},{0,0,0,0,0,0,0},
};
_Static_assert(sizeof(glyph_names) - 1 == sizeof(glyphs) / sizeof(glyphs[0]),
               "each character needs one glyph");

static uint32_t rgb(const struct surface *s, uint32_t value)
{
    uint32_t pixel = 0;
    const struct fb_bitfield fields[] = {s->format.red, s->format.green, s->format.blue};

    for (unsigned i = 0; i < 3; i++)
        pixel |= ((value >> (16 - i * 8)) & 255) << fields[i].offset;
    if (s->format.transp.length == 8)
        pixel |= 255u << s->format.transp.offset;
    return pixel;
}

static void box(struct surface *s, int x, int y, int w, int h, int radius, uint32_t color)
{
    for (int row = 0; row < h; row++) {
        int dy = row < radius ? radius - row - 1 : row >= h - radius ? row - h + radius : 0;
        for (int col = 0; col < w; col++) {
            int dx = col < radius ? radius - col - 1 : col >= w - radius ? col - w + radius : 0;
            if (dx * dx + dy * dy <= radius * radius)
                s->pixels[(y + row) * s->pitch + x + col] = color;
        }
    }
}

static void text(struct surface *s, const char *label, int y, int scale, uint32_t color)
{
    int x = (s->width - ((int)strlen(label) * 6 - 1) * scale) / 2;

    for (; *label; label++, x += 6 * scale) {
        const char *glyph = strchr(glyph_names, *label);
        if (!glyph)
            continue;
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (glyphs[glyph - glyph_names][row] & (16 >> col))
                    box(s, x + col * scale, y + row * scale, scale, scale, 0, color);
    }
}

static void draw(struct surface *s, int capacity, int charging)
{
    char percent[16];
    int unit = s->width < s->height ? s->width / 120 : s->height / 120;
    int x = s->width / 2 - 16 * unit, y = s->height / 2 - 29 * unit;
    int fill = capacity < 0 ? 0 : capacity * 28 * unit / 100;
    uint32_t accent = rgb(s, capacity < 0 ? 0x77839a : capacity < 20 ? 0xff605a :
                          capacity < 80 ? 0xffce54 : 0x58dc85);
    uint32_t white = rgb(s, 0xf0f3f7), dim = rgb(s, 0x9ba6b5);

    box(s, x, y, 32 * unit, 17 * unit, 3 * unit, white);
    box(s, x + 32 * unit, y + 5 * unit, 2 * unit, 7 * unit, unit, white);
    box(s, x + unit, y + unit, 30 * unit, 15 * unit, 2 * unit, rgb(s, 0x171d27));
    if (fill)
        box(s, x + 2 * unit, y + 2 * unit, fill, 13 * unit,
            fill < 2 * unit ? 0 : unit, accent);
    if (capacity >= 0)
        snprintf(percent, sizeof(percent), "%d%%", capacity);
    else
        strcpy(percent, "--");
    text(s, percent, y + 25 * unit, 2 * unit, white);
    text(s, charging == 2 ? "FULL" : charging ? "CHARGING" : "USB POWER",
         y + 44 * unit, unit / 2, accent);
    text(s, "HOLD POWER TO START", y + 55 * unit, unit / 2, dim);
}

int main(int argc, char **argv)
{
    struct fb_fix_screeninfo fixed;
    struct surface s;
    char *end;
    size_t size;
    long capacity;
    int fd, status = 1;

    if (argc != 3)
        return 1;
    capacity = strtol(argv[1], &end, 10);
    if (*end || end == argv[1] || capacity < 0 || capacity > 100)
        capacity = -1;
    fd = open("/dev/fb0", O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return 1;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fixed) < 0 ||
        ioctl(fd, FBIOGET_VSCREENINFO, &s.format) < 0)
        goto close_fb;
    if (s.format.bits_per_pixel != 32 || fixed.line_length % 4 ||
        s.format.xoffset || s.format.yoffset || s.format.xres < 480 ||
        s.format.yres < 480 || s.format.xres > 4320 || s.format.yres > 4320 ||
        s.format.red.length != 8 || s.format.green.length != 8 ||
        s.format.blue.length != 8 || s.format.red.offset > 24 ||
        s.format.green.offset > 24 || s.format.blue.offset > 24 ||
        (s.format.transp.length == 8 && s.format.transp.offset > 24))
        goto close_fb;
    s.width = s.format.xres;
    s.height = s.format.yres;
    s.pitch = fixed.line_length / 4;
    size = (size_t)fixed.line_length * s.height;
    if (s.pitch < s.width || size > fixed.smem_len)
        goto close_fb;
    s.pixels = calloc(1, size);
    if (!s.pixels)
        goto close_fb;
    draw(&s, capacity, !strcmp(argv[2], "Full") ? 2 : !strcmp(argv[2], "Charging"));
    for (size_t done = 0; done < size;) {
        ssize_t n = write(fd, (char *)s.pixels + done, size - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            goto free_fb;
        done += n;
    }
    status = 0;
free_fb:
    free(s.pixels);
close_fb:
    close(fd);
    return status;
}
