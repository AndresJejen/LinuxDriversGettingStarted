/*
 * LESSON 4 — ioctl (I/O Control)
 * ────────────────────────────────
 * ioctl lets userspace send control commands to a driver — things that
 * don't fit the read/write model (e.g. "set baud rate", "query device status").
 *
 * New concepts:
 *   • _IO / _IOR / _IOW / _IOWR macros — encode type + number + data size
 *     into the ioctl command integer
 *   • unlocked_ioctl handler
 *   • Shared header between driver and userspace test program
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include "ioctl_cmds.h"    /* shared command definitions */

#define DEVICE_NAME "ioctldev"
#define CLASS_NAME  "ioctldev_class"

static dev_t        dev_num;
static struct cdev  my_cdev;
static struct class *dev_class;

/* Driver's internal state — exposed/modified via ioctl */
static struct driver_config current_config = {
    .speed  = 9600,
    .parity = 0,
    .debug  = 0,
};
static int message_count = 0;

/* ── ioctl handler ─────────────────────────────────────────────────────── */
/*
 * cmd:  the ioctl command integer (built with _IO/_IOR/_IOW/_IOWR macros)
 * arg:  a single unsigned long — may be a value or a pointer to a struct
 */
static long ioctl_handler(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct driver_config cfg;
    int val;

    switch (cmd) {

    /* ─ GET_CONFIG: copy current config to userspace ─ */
    case IOCTL_GET_CONFIG:
        if (copy_to_user((struct driver_config __user *)arg,
                         &current_config, sizeof(current_config)))
            return -EFAULT;
        printk(KERN_INFO "ioctldev: GET_CONFIG speed=%d parity=%d debug=%d\n",
               current_config.speed, current_config.parity,
               current_config.debug);
        break;

    /* ─ SET_CONFIG: copy new config from userspace ─ */
    case IOCTL_SET_CONFIG:
        if (copy_from_user(&cfg, (struct driver_config __user *)arg,
                           sizeof(cfg)))
            return -EFAULT;
        /* Validate before applying */
        if (cfg.speed <= 0 || cfg.speed > 115200)
            return -EINVAL;
        current_config = cfg;
        printk(KERN_INFO "ioctldev: SET_CONFIG speed=%d parity=%d debug=%d\n",
               cfg.speed, cfg.parity, cfg.debug);
        break;

    /* ─ SET_DEBUG: simple integer arg (no struct needed) ─ */
    case IOCTL_SET_DEBUG:
        if (get_user(val, (int __user *)arg))
            return -EFAULT;
        current_config.debug = val;
        printk(KERN_INFO "ioctldev: debug set to %d\n", val);
        break;

    /* ─ GET_MSG_COUNT: no arg — return value via return code ─ */
    case IOCTL_GET_MSG_COUNT:
        return message_count;

    /* ─ RESET: no arg ─ */
    case IOCTL_RESET:
        message_count = 0;
        current_config.speed  = 9600;
        current_config.parity = 0;
        current_config.debug  = 0;
        printk(KERN_INFO "ioctldev: reset to defaults\n");
        break;

    default:
        return -ENOTTY;   /* "not a typewriter" — traditional ioctl error */
    }
    return 0;
}

static int ioctl_open(struct inode *i, struct file *f)    { return 0; }
static int ioctl_release(struct inode *i, struct file *f) { return 0; }

static ssize_t ioctl_write(struct file *file, const char __user *buf,
                            size_t count, loff_t *ppos)
{
    message_count++;
    printk(KERN_INFO "ioctldev: write, message_count=%d\n", message_count);
    return count;   /* pretend we consumed all bytes */
}

static const struct file_operations fops = {
    .owner          = THIS_MODULE,
    .open           = ioctl_open,
    .release        = ioctl_release,
    .write          = ioctl_write,
    .unlocked_ioctl = ioctl_handler,
};

static int __init ioctl_init(void)
{
    int ret;
    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) return ret;

    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, dev_num, 1);
    if (ret < 0) { unregister_chrdev_region(dev_num, 1); return ret; }

    dev_class = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(dev_class)) {
        cdev_del(&my_cdev);
        unregister_chrdev_region(dev_num, 1);
        return PTR_ERR(dev_class);
    }
    device_create(dev_class, NULL, dev_num, NULL, DEVICE_NAME);
    printk(KERN_INFO "ioctldev: loaded\n");
    return 0;
}

static void __exit ioctl_exit(void)
{
    device_destroy(dev_class, dev_num);
    class_destroy(dev_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);
    printk(KERN_INFO "ioctldev: removed\n");
}

module_init(ioctl_init);
module_exit(ioctl_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("You");
MODULE_DESCRIPTION("Lesson 4: ioctl commands");
MODULE_VERSION("1.0");
