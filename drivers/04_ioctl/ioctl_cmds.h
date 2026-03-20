/*
 * ioctl_cmds.h — shared between the kernel driver and userspace test program
 *
 * ioctl command encoding:
 *   _IO  (type, nr)           — no data transfer
 *   _IOR (type, nr, datatype) — read from driver  (driver → user)
 *   _IOW (type, nr, datatype) — write to driver   (user  → driver)
 *   _IOWR(type, nr, datatype) — both directions
 *
 *   'type'  is a magic number that identifies this driver (avoid collisions)
 *   'nr'    is a sequential command number within this driver
 *   datatype determines the size encoded in the command integer
 */

#ifndef IOCTL_CMDS_H
#define IOCTL_CMDS_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>   /* userspace version */
#endif

#define IOCTL_MAGIC  'D'   /* pick a unique magic — see Documentation/ioctl/ioctl-number.rst */

/* Config structure passed between userspace and driver */
struct driver_config {
    int speed;     /* baud rate (simulated) */
    int parity;    /* 0=none, 1=odd, 2=even */
    int debug;     /* debug verbosity level  */
};

/* Command definitions */
#define IOCTL_GET_CONFIG   _IOR (IOCTL_MAGIC, 0, struct driver_config)
#define IOCTL_SET_CONFIG   _IOW (IOCTL_MAGIC, 1, struct driver_config)
#define IOCTL_SET_DEBUG    _IOW (IOCTL_MAGIC, 2, int)
#define IOCTL_GET_MSG_COUNT _IO (IOCTL_MAGIC, 3)
#define IOCTL_RESET         _IO (IOCTL_MAGIC, 4)

#endif /* IOCTL_CMDS_H */
