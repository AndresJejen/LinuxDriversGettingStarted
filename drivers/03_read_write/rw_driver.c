/*
 * LESSON 3 — Read/Write with a Circular Buffer + Wait Queues
 * ────────────────────────────────────────────────────────────
 * This driver behaves like a simple pipe:
 *   write(fd, data, n)  → stores data in a kernel circular buffer
 *   read(fd, buf,  n)  → retrieves data from the buffer
 *
 * New concepts:
 *   • Kernel memory allocation: kmalloc / kfree
 *   • Mutual exclusion:         mutex_lock / mutex_unlock
 *   • Blocking I/O:             wait_queue_head_t, wait_event_interruptible,
 *                                wake_up_interruptible
 *   • O_NONBLOCK support
 *
 * Why wait queues?
 *   If a reader calls read() but the buffer is empty, it should SLEEP (not
 *   spin-loop burning CPU) until a writer adds data.  Linux wait queues
 *   implement this efficiently: the reader parks itself on a queue; the
 *   writer wakes it up when new data arrives.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/slab.h>        /* kmalloc, kfree */
#include <linux/mutex.h>       /* mutex_lock, mutex_unlock */
#include <linux/wait.h>        /* wait_queue_head_t */
#include <linux/sched.h>       /* TASK_INTERRUPTIBLE */

#define DEVICE_NAME "rwdev"
#define CLASS_NAME  "rwdev_class"
#define BUF_SIZE    1024       /* circular buffer capacity */

/* ── Circular buffer ────────────────────────────────────────────────────── */
static char   *circ_buf;       /* allocated in init */
static int     head = 0;       /* write position */
static int     tail = 0;       /* read  position */
static int     count = 0;      /* bytes currently in buffer */

/* ── Synchronisation primitives ─────────────────────────────────────────── */
static DEFINE_MUTEX(buf_mutex);         /* protects head/tail/count */
static DECLARE_WAIT_QUEUE_HEAD(read_q); /* readers wait here */
static DECLARE_WAIT_QUEUE_HEAD(write_q);/* writers wait here (buffer full) */

/* ── Device bookkeeping ─────────────────────────────────────────────────── */
static dev_t        dev_num;
static struct cdev  my_cdev;
static struct class *dev_class;

/* ── Helper: bytes available for writing ─────────────────────────────────── */
static inline int space_available(void) { return BUF_SIZE - count; }

/* ── open / release ─────────────────────────────────────────────────────── */
static int rwdev_open(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "rwdev: opened\n");
    return 0;
}

static int rwdev_release(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "rwdev: closed\n");
    return 0;
}

/* ── read ───────────────────────────────────────────────────────────────── */
static ssize_t rwdev_read(struct file *file, char __user *buf,
                           size_t req, loff_t *ppos)
{
    int read_bytes = 0;

    /*
     * wait_event_interruptible(queue, condition)
     *   Puts this task to sleep on 'queue' until 'condition' is true
     *   OR a signal (Ctrl-C) arrives.
     *   Returns -ERESTARTSYS if interrupted by a signal.
     */
    if (wait_event_interruptible(read_q,
            count > 0 || (file->f_flags & O_NONBLOCK)))
        return -ERESTARTSYS;

    if (count == 0 && (file->f_flags & O_NONBLOCK))
        return -EAGAIN;    /* non-blocking: tell caller "try again later" */

    mutex_lock(&buf_mutex);

    /* Read up to min(req, available) bytes from the circular buffer */
    while (read_bytes < (int)req && count > 0) {
        char byte = circ_buf[tail];
        tail = (tail + 1) % BUF_SIZE;
        count--;

        if (put_user(byte, buf + read_bytes)) {   /* byte → userspace */
            mutex_unlock(&buf_mutex);
            return -EFAULT;
        }
        read_bytes++;
    }

    mutex_unlock(&buf_mutex);

    /* Wake up any writers that were blocked on a full buffer */
    wake_up_interruptible(&write_q);

    printk(KERN_INFO "rwdev: read %d bytes\n", read_bytes);
    return read_bytes;
}

/* ── write ──────────────────────────────────────────────────────────────── */
static ssize_t rwdev_write(struct file *file, const char __user *buf,
                            size_t count_req, loff_t *ppos)
{
    int written = 0;

    /* Block until space is available (or non-blocking) */
    if (wait_event_interruptible(write_q,
            space_available() > 0 || (file->f_flags & O_NONBLOCK)))
        return -ERESTARTSYS;

    if (space_available() == 0 && (file->f_flags & O_NONBLOCK))
        return -EAGAIN;

    mutex_lock(&buf_mutex);

    while (written < (int)count_req && space_available() > 0) {
        char byte;
        if (get_user(byte, buf + written)) {   /* userspace → byte */
            mutex_unlock(&buf_mutex);
            return -EFAULT;
        }
        circ_buf[head] = byte;
        head = (head + 1) % BUF_SIZE;
        count++;
        written++;
    }

    mutex_unlock(&buf_mutex);

    /* Wake up readers that were waiting for data */
    wake_up_interruptible(&read_q);

    printk(KERN_INFO "rwdev: wrote %d bytes\n", written);
    return written;
}

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = rwdev_open,
    .release = rwdev_release,
    .read    = rwdev_read,
    .write   = rwdev_write,
};

/* ── init / exit ─────────────────────────────────────────────────────────── */
static int __init rwdev_init(void)
{
    int ret;

    /* Allocate the circular buffer in kernel heap memory */
    circ_buf = kmalloc(BUF_SIZE, GFP_KERNEL);
    /*
     * GFP_KERNEL = "normal kernel allocation, may sleep".
     * GFP_ATOMIC  would be used in interrupt context (cannot sleep).
     */
    if (!circ_buf)
        return -ENOMEM;

    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) { kfree(circ_buf); return ret; }

    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, dev_num, 1);
    if (ret < 0) { goto err_chrdev; }

    dev_class = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(dev_class)) { ret = PTR_ERR(dev_class); goto err_cdev; }

    if (IS_ERR(device_create(dev_class, NULL, dev_num, NULL, DEVICE_NAME))) {
        ret = -1; goto err_class;
    }

    printk(KERN_INFO "rwdev: ready, buffer=%d bytes\n", BUF_SIZE);
    return 0;

err_class:  class_destroy(dev_class);
err_cdev:   cdev_del(&my_cdev);
err_chrdev: unregister_chrdev_region(dev_num, 1);
            kfree(circ_buf);
    return ret;
}

static void __exit rwdev_exit(void)
{
    device_destroy(dev_class, dev_num);
    class_destroy(dev_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);
    kfree(circ_buf);
    printk(KERN_INFO "rwdev: removed\n");
}

module_init(rwdev_init);
module_exit(rwdev_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("You");
MODULE_DESCRIPTION("Lesson 3: circular buffer with blocking I/O and wait queues");
MODULE_VERSION("1.0");
