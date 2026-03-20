/*
 * LESSON 1 — Hello, Kernel!
 * ─────────────────────────
 * The simplest possible kernel module.
 *
 * Key concepts:
 *   • module_init / module_exit — entry and exit hooks
 *   • printk()   — kernel logging (like printf but for the kernel)
 *   • KERN_INFO  — log level prefix (DEBUG < INFO < NOTICE < WARNING < ERR < CRIT)
 *   • MODULE_*   — metadata macros embedded in the .ko binary
 *
 * How the kernel sees this:
 *   When you run `insmod hello.ko` the kernel calls hello_init().
 *   When you run `rmmod hello`    the kernel calls hello_exit().
 *   Messages appear in the kernel ring buffer: read with `dmesg`.
 */

#include <linux/init.h>    /* module_init, module_exit */
#include <linux/module.h>  /* MODULE_LICENSE, MODULE_AUTHOR, printk */
#include <linux/kernel.h>  /* KERN_INFO */

/* ── init: called on insmod ─────────────────────────────────────────────── */
static int __init hello_init(void)
{
    /*
     * printk() is the kernel's printf.
     * KERN_INFO is a string prefix that sets the log level.
     * The message ends up in /var/log/kern.log and `dmesg`.
     */
    printk(KERN_INFO "hello: module loaded — welcome to the kernel!\n");
    return 0;   /* 0 = success; non-zero aborts loading */
}

/* ── exit: called on rmmod ──────────────────────────────────────────────── */
static void __exit hello_exit(void)
{
    printk(KERN_INFO "hello: module unloaded — goodbye!\n");
}

/* Register the hooks */
module_init(hello_init);
module_exit(hello_exit);

/* Metadata — visible via `modinfo hello.ko` */
MODULE_LICENSE("GPL");
MODULE_AUTHOR("You");
MODULE_DESCRIPTION("Lesson 1: minimal hello-world kernel module");
MODULE_VERSION("1.0");
