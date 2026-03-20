/*
 * LESSON 2 — Character Device Driver
 * ────────────────────────────────────
 * A character device is the most common driver type.
 * It appears as a file under /dev/ and supports open/close/read/write.
 *
 * Key concepts:
 *   • Major / Minor numbers — how the kernel identifies devices
 *   • struct file_operations  — the "vtable" of callbacks for file syscalls
 *   • alloc_chrdev_region()  — dynamically request a major number from kernel
 *   • cdev_init / cdev_add   — register our callbacks with the kernel
 *   • class_create / device_create — make /dev/chardev appear automatically
 *
 * After loading:
 *   ls -l /dev/chardev        → shows the device file
 *   cat /dev/chardev          → calls chardev_read()
 *   echo "hi" > /dev/chardev  → calls chardev_write()
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>          /* file_operations, alloc_chrdev_region */
#include <linux/cdev.h>        /* cdev_init, cdev_add */
#include <linux/device.h>      /* class_create, device_create */
#include <linux/uaccess.h>     /* copy_to_user, copy_from_user */

/* ── Constants ─────────────────────────────────────────────────────────── */
#define DEVICE_NAME  "chardev"
#define CLASS_NAME   "chardev_class"
#define BUF_SIZE     256

/* ── Module-level state ─────────────────────────────────────────────────── */
static dev_t        dev_num;        /* major:minor packed into one integer */
static struct cdev  my_cdev;        /* kernel's representation of our device */
static struct class *dev_class;     /* /sys/class/chardev_class */
static char         kernel_buf[BUF_SIZE] = "Hello from the kernel!\n";
static int          buf_len = 23;   /* length of the initial message */

/* ── file_operations callbacks ──────────────────────────────────────────── */

/*
 * open() — called when a process opens /dev/chardev
 * inode: filesystem metadata (contains major/minor)
 * file:  per-open-file state (position, flags, private_data)
 */
static int chardev_open(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "chardev: opened by PID %d\n", current->pid);
    return 0;
}

/*
 * release() — called when the last reference to the file is closed
 */
static int chardev_release(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "chardev: closed\n");
    return 0;
}

/*
 * read() — called when userspace calls read(fd, buf, count)
 *
 * @buf:   userspace buffer  — NEVER dereference directly (different address space!)
 * @count: how many bytes userspace wants
 * @ppos:  current file position (like ftell)
 *
 * copy_to_user(dst_user, src_kernel, n) safely crosses the kernel/user boundary.
 * Returns 0 on full success, or the number of bytes NOT copied on failure.
 */
static ssize_t chardev_read(struct file *file, char __user *buf,
                             size_t count, loff_t *ppos)
{
    int bytes_to_send;

    /* EOF: if position is already past end of data, return 0 */
    if (*ppos >= buf_len)
        return 0;

    bytes_to_send = min((int)(buf_len - *ppos), (int)count);

    if (copy_to_user(buf, kernel_buf + *ppos, bytes_to_send)) {
        printk(KERN_ERR "chardev: copy_to_user failed\n");
        return -EFAULT;   /* -EFAULT = bad address */
    }

    *ppos += bytes_to_send;
    printk(KERN_INFO "chardev: sent %d bytes to userspace\n", bytes_to_send);
    return bytes_to_send;
}

/*
 * write() — called when userspace calls write(fd, buf, count)
 *
 * copy_from_user(dst_kernel, src_user, n) — safe kernel←user copy.
 */
static ssize_t chardev_write(struct file *file, const char __user *buf,
                              size_t count, loff_t *ppos)
{
    int bytes_to_recv = min((int)count, BUF_SIZE - 1);

    if (copy_from_user(kernel_buf, buf, bytes_to_recv)) {
        printk(KERN_ERR "chardev: copy_from_user failed\n");
        return -EFAULT;
    }

    kernel_buf[bytes_to_recv] = '\0';
    buf_len = bytes_to_recv;

    printk(KERN_INFO "chardev: received %d bytes: \"%s\"\n",
           bytes_to_recv, kernel_buf);
    return bytes_to_recv;
}

/*
 * file_operations — the "vtable" that connects VFS syscalls to our functions.
 * Fields not set default to NULL (= not supported, returns -EINVAL to caller).
 */
static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = chardev_open,
    .release = chardev_release,
    .read    = chardev_read,
    .write   = chardev_write,
};

/* ── Module init ─────────────────────────────────────────────────────────── */
static int __init chardev_init(void)
{
    int ret;

    /*
     * Step 1: Ask the kernel for a major:minor number.
     * alloc_chrdev_region() picks a free major number for us (dynamic allocation).
     * dev_num now holds the packed major:minor.  MAJOR(dev_num) / MINOR(dev_num)
     * extract the components.
     */
    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        printk(KERN_ERR "chardev: failed to allocate device number\n");
        return ret;
    }
    printk(KERN_INFO "chardev: allocated major=%d minor=%d\n",
           MAJOR(dev_num), MINOR(dev_num));

    /*
     * Step 2: Initialize the cdev structure and tell the kernel which
     * file_operations to use for this device.
     */
    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;

    ret = cdev_add(&my_cdev, dev_num, 1);
    if (ret < 0) {
        unregister_chrdev_region(dev_num, 1);
        return ret;
    }

    /*
     * Step 3: Create a device class (visible under /sys/class/) and a
     * device node so udev automatically creates /dev/chardev.
     */
    dev_class = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(dev_class)) {
        cdev_del(&my_cdev);
        unregister_chrdev_region(dev_num, 1);
        return PTR_ERR(dev_class);
    }

    if (IS_ERR(device_create(dev_class, NULL, dev_num, NULL, DEVICE_NAME))) {
        class_destroy(dev_class);
        cdev_del(&my_cdev);
        unregister_chrdev_region(dev_num, 1);
        return -1;
    }

    printk(KERN_INFO "chardev: /dev/%s created\n", DEVICE_NAME);
    return 0;
}

/* ── Module exit ─────────────────────────────────────────────────────────── */
static void __exit chardev_exit(void)
{
    /* Tear down in reverse order of setup */
    device_destroy(dev_class, dev_num);
    class_destroy(dev_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);
    printk(KERN_INFO "chardev: removed\n");
}

module_init(chardev_init);
module_exit(chardev_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("You");
MODULE_DESCRIPTION("Lesson 2: character device with read/write");
MODULE_VERSION("1.0");
