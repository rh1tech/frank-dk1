/*
 * frank-dk1 — a file onto the card over the USB console, the card staying
 * in the board (tools/put.py sends it):
 *
 *   ~C put PATH SIZE~    -> "PUT READY"
 *   then SIZE bytes in blocks of 4096 (the last shorter), each answered by
 *   "PUT ACK n" (n: bytes so far) once it is on the card, and at the end
 *   "PUT DONE n SUM" (SUM: the bytes' FNV-1a, 8 hex digits) or "PUT ERROR ...".
 *
 * PATH is the game folder's (music/keeper02.fdm); its folder is made if it
 * is missing. The file is written as PATH.tmp and renamed over PATH when
 * all of it came. The game stops while it comes; the picture goes on.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "frank/platform.h"
#include "pico/stdlib.h"

#define PUT_BLOCK 4096
#define PUT_WAIT_US 5000000

static void cmd_put(const char *args)
{
    char path[200], tmp[210];
    unsigned long size = 0;
    if (!args || sscanf(args, "%199s %lu", path, &size) != 2) {
        printf("PUT ERROR usage: put PATH SIZE\n");
        return;
    }
    char *slash = strrchr(path, '/');
    if (slash) {
        *slash = 0;
        mkdir(path, 0777);
        *slash = '/';
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        printf("PUT ERROR cannot create %s\n", tmp);
        return;
    }
    char *buf = frank_psram_malloc(PUT_BLOCK); /* not SRAM: only while a file comes */
    if (!buf) {
        close(fd);
        unlink(tmp);
        printf("PUT ERROR no memory\n");
        return;
    }
    uint32_t sum = 2166136261u;
    unsigned long got = 0;
    uint32_t t_rx = 0, t_wr = 0, t;
    printf("PUT READY\n");
    stdio_flush();
    while (got < size) {
        int want = size - got < PUT_BLOCK ? (int)(size - got) : PUT_BLOCK;
        int n = 0;
        t = time_us_32();
        while (n < want) {
            int k = stdio_get_until(buf + n, want - n, make_timeout_time_us(PUT_WAIT_US));
            if (k <= 0)
                break;
            n += k;
        }
        t_rx += time_us_32() - t;
        frank_watchdog_feed();
        if (n < want) {
            close(fd);
            unlink(tmp);
            free(buf);
            printf("PUT ERROR stopped at %lu of %lu\n", got + n, size);
            return;
        }
        for (int i = 0; i < n; i++)
            sum = (sum ^ (uint8_t)buf[i]) * 16777619u;
        t = time_us_32();
        int wrote = write(fd, buf, n);
        t_wr += time_us_32() - t;
        if (wrote != n) {
            close(fd);
            unlink(tmp);
            free(buf);
            printf("PUT ERROR the card is full or failed at %lu\n", got);
            return;
        }
        got += n;
        printf("PUT ACK %lu\n", got);
        stdio_flush();
    }
    free(buf);
    if (close(fd) != 0) {
        unlink(tmp);
        printf("PUT ERROR closing %s\n", tmp);
        return;
    }
    unlink(path);
    if (rename(tmp, path) != 0) {
        printf("PUT ERROR cannot rename %s\n", tmp);
        return;
    }
    printf("PUT TIME receiving %lu ms, writing %lu ms\n", (unsigned long)(t_rx / 1000), (unsigned long)(t_wr / 1000));
    printf("PUT DONE %lu %08lx\n", got, (unsigned long)sum);
}

static void cmd_rm(const char *args)
{
    printf("rm: %s\n", args && *args && unlink(args) == 0 ? "done" : "failed");
}

void kfx_put_init(void)
{
    frank_console_add("rm", cmd_rm, "PATH: a file off the card");
    frank_console_add("put", cmd_put, "PATH SIZE: a file onto the card (tools/put.py)");
}
