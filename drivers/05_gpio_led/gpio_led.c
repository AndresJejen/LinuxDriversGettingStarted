/*
 * LESSON 5 — GPIO LED Driver (Raspberry Pi)
 * ──────────────────────────────────────────
 * Controls a physical LED wired to GPIO 17 (physical pin 11).
 *
 * Circuit:
 *   GPIO17 (pin 11) ──[ 330Ω ]──[ LED >|]── GND (pin 9)
 *
 * Userspace interface:
 *   echo 1 | sudo tee /dev/gpio_led   → LED ON
 *   echo 0 | sudo tee /dev/gpio_led   → LED OFF
 *   cat /dev/gpio_led                 → print current state (0 or 1)
 *
 * New concepts:
 *   • gpio_request()          — claim a GPIO pin so no other driver uses it
 *   • gpio_direction_output() — configure pin as output, set initial value
 *   • gpio_set_value()        — drive the pin HIGH (1) or LOW (0)
 *   • gpio_get_value()        — read current pin state
 *   • gpio_free()             — release the pin on unload
 *
 * Note on GPIO numbering:
 *   Linux uses the Broadcom (BCM) GPIO number, NOT the physical pin number.
 *   GPIO 17  =  BCM 17  =  physical header pin 11.
 *   Run `pinout` on the Pi for a full map.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/gpio.h>        /* gpio_request, gpio_set_value, … */

/* ── Configuration ───────────────────────────────────────────────────────── */
#define DEVICE_NAME  "gpio_led"
#define CLASS_NAME   "gpio_led_class"
#define GPIO_LED_PIN  17       /* BCM GPIO 17 = physical pin 11 */

/* ── Module state ────────────────────────────────────────────────────────── */
static dev_t        dev_num;
static struct cdev  my_cdev;
static struct class *dev_class;
static int          led_state = 0;   /* 0 = off, 1 = on */

/* ── file operations ─────────────────────────────────────────────────────── */

/*
 * read() — report the current LED state back to userspace
 * User runs: cat /dev/gpio_led   →  prints "0\n" or "1\n"
 */
static ssize_t led_read(struct file *file, char __user *buf,
                         size_t count, loff_t *ppos)
{
    char msg[4];
    int  len;

    /* Only send data once per open (ppos guards against infinite loop in cat) */
    if (*ppos > 0)
        return 0;

    len = snprintf(msg, sizeof(msg), "%d\n", led_state);

    if (copy_to_user(buf, msg, len))
        return -EFAULT;

    *ppos += len;
    return len;
}

/*
 * write() — receive "0" or "1" from userspace and drive the pin
 *
 * echo 1 | sudo tee /dev/gpio_led
 *   → buf contains "1\n", count = 2
 *
 * gpio_set_value(pin, value):
 *   value = 0  →  pin driven LOW  (0 V)  →  no current through LED  →  OFF
 *   value = 1  →  pin driven HIGH (3.3V) →  current flows          →  ON
 */
static ssize_t led_write(struct file *file, const char __user *buf,
                          size_t count, loff_t *ppos)
{
    char kbuf[4] = {0};
    int  new_state;

    if (count > sizeof(kbuf) - 1)
        return -EINVAL;

    if (copy_from_user(kbuf, buf, count))
        return -EFAULT;

    /* kbuf[0] is '0' (ASCII 48) or '1' (ASCII 49) */
    if (kbuf[0] == '1')
        new_state = 1;
    else if (kbuf[0] == '0')
        new_state = 0;
    else
        return -EINVAL;    /* reject anything that isn't "0" or "1" */

    led_state = new_state;

    /*
     * This is the line that actually moves electrons:
     * gpio_set_value drives the GPIO pin HIGH or LOW.
     * The voltage change flows through the resistor and LED → light.
     */
    gpio_set_value(GPIO_LED_PIN, led_state);

    printk(KERN_INFO "gpio_led: LED %s\n", led_state ? "ON" : "OFF");
    return count;
}

static int led_open(struct inode *i, struct file *f)    { return 0; }
static int led_release(struct inode *i, struct file *f) { return 0; }

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = led_open,
    .release = led_release,
    .read    = led_read,
    .write   = led_write,
};

/* ── init ────────────────────────────────────────────────────────────────── */
static int __init gpio_led_init(void)
{
    int ret;

    /*
     * Step 1: Request the GPIO pin.
     * "gpio_led" is a label — appears in /sys/kernel/debug/gpio
     * so you can see who owns each pin.
     * Fails with -EBUSY if another driver already claimed this pin.
     */
    ret = gpio_request(GPIO_LED_PIN, "gpio_led");
    if (ret) {
        printk(KERN_ERR "gpio_led: cannot claim GPIO %d (ret=%d)\n",
               GPIO_LED_PIN, ret);
        return ret;
    }

    /*
     * Step 2: Set direction to output, initial value = 0 (LED off).
     * A pin in INPUT mode cannot source current — you must set OUTPUT
     * before calling gpio_set_value.
     */
    ret = gpio_direction_output(GPIO_LED_PIN, 0);
    if (ret) {
        printk(KERN_ERR "gpio_led: cannot set GPIO %d as output\n", GPIO_LED_PIN);
        gpio_free(GPIO_LED_PIN);
        return ret;
    }

    /* Step 3: Register the character device so /dev/gpio_led appears */
    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) { gpio_free(GPIO_LED_PIN); return ret; }

    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, dev_num, 1);
    if (ret < 0) { goto err_chrdev; }

    dev_class = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(dev_class)) { ret = PTR_ERR(dev_class); goto err_cdev; }

    if (IS_ERR(device_create(dev_class, NULL, dev_num, NULL, DEVICE_NAME))) {
        ret = -1; goto err_class;
    }

    printk(KERN_INFO "gpio_led: ready — LED on GPIO %d is OFF\n", GPIO_LED_PIN);
    printk(KERN_INFO "gpio_led: echo 1 | sudo tee /dev/gpio_led  to turn on\n");
    return 0;

err_class:  class_destroy(dev_class);
err_cdev:   cdev_del(&my_cdev);
err_chrdev: unregister_chrdev_region(dev_num, 1);
            gpio_free(GPIO_LED_PIN);
    return ret;
}

/* ── exit ────────────────────────────────────────────────────────────────── */
static void __exit gpio_led_exit(void)
{
    /* Make sure the LED is off when the driver is removed */
    gpio_set_value(GPIO_LED_PIN, 0);

    device_destroy(dev_class, dev_num);
    class_destroy(dev_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);

    /* Always free the GPIO — otherwise the pin stays claimed until reboot */
    gpio_free(GPIO_LED_PIN);

    printk(KERN_INFO "gpio_led: removed, LED off, GPIO %d released\n", GPIO_LED_PIN);
}

module_init(gpio_led_init);
module_exit(gpio_led_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("You");
MODULE_DESCRIPTION("Lesson 5: GPIO LED driver for Raspberry Pi");
MODULE_VERSION("1.0");
