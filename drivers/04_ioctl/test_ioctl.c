/*
 * test_ioctl.c — userspace test program for Lesson 4
 *
 * Compile:  gcc -o test_ioctl test_ioctl.c
 * Run:      ./test_ioctl
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <sys/ioctl.h>
#include "ioctl_cmds.h"   /* same header as the driver */

int main(void)
{
    int fd = open("/dev/ioctldev", O_RDWR);
    if (fd < 0) {
        perror("open /dev/ioctldev");
        return 1;
    }

    /* ── Read current config ─────────────────────────────────────────── */
    struct driver_config cfg;
    if (ioctl(fd, IOCTL_GET_CONFIG, &cfg) < 0) {
        perror("IOCTL_GET_CONFIG");
        return 1;
    }
    printf("Current config: speed=%d  parity=%d  debug=%d\n",
           cfg.speed, cfg.parity, cfg.debug);

    /* ── Change config ───────────────────────────────────────────────── */
    cfg.speed  = 115200;
    cfg.parity = 1;
    cfg.debug  = 2;
    if (ioctl(fd, IOCTL_SET_CONFIG, &cfg) < 0) {
        perror("IOCTL_SET_CONFIG");
        return 1;
    }
    printf("Set config: speed=%d  parity=%d  debug=%d\n",
           cfg.speed, cfg.parity, cfg.debug);

    /* ── Write some "messages" then count them ───────────────────────── */
    write(fd, "hello", 5);
    write(fd, "world", 5);
    int count = ioctl(fd, IOCTL_GET_MSG_COUNT);
    printf("Message count: %d\n", count);

    /* ── Reset driver state ──────────────────────────────────────────── */
    ioctl(fd, IOCTL_RESET);

    if (ioctl(fd, IOCTL_GET_CONFIG, &cfg) == 0)
        printf("After reset:   speed=%d  parity=%d  debug=%d\n",
               cfg.speed, cfg.parity, cfg.debug);

    close(fd);
    printf("Done.\n");
    return 0;
}
