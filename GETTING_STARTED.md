# Getting Started — Linux Device Drivers

A ground-up explanation of what a driver is, how the kernel works,
and the mental models you need before writing a single line of C.

---

## 1. Two worlds: userspace and kernel space

Every Linux system is split into two completely separate memory worlds.

```
┌──────────────────────────────────────────────────────────┐
│  USERSPACE                                               │
│  Your C program, Python script, shell, browser…          │
│  Lives at virtual addresses 0x0000… → ~0x7FFF…          │
│  Can crash without affecting anything else               │
└───────────────────────────┬──────────────────────────────┘
                            │  syscall boundary
                            │  (a privileged CPU instruction)
┌───────────────────────────▼──────────────────────────────┐
│  KERNEL SPACE                                            │
│  The Linux kernel + all loaded drivers                   │
│  Lives at virtual addresses ~0xFFFF…                     │
│  One bug can panic or corrupt the entire system          │
└──────────────────────────────────────────────────────────┘
```

**Why this split?**
If every program could directly touch hardware registers or other
programs' memory, one crashed process would take down everything.
The CPU enforces the boundary in hardware (ring 0 vs ring 3).

**What does "crossing the boundary" look like?**

```c
// Userspace code
int fd = open("/dev/mydevice", O_RDWR);   // triggers sys_open in kernel
read(fd, buf, 64);                         // triggers sys_read in kernel
```

The `open()` / `read()` calls in your C code are thin wrappers in glibc.
They execute a special `syscall` CPU instruction that switches to ring 0 and
jumps into the kernel. The kernel does the work, then hands control back.

---

## 2. What is a driver?

A driver is **kernel code that translates generic file operations into
hardware-specific actions.**

```
Userspace says:   write(fd, "on", 2)
Kernel asks:      which driver owns this fd?
Driver does:      set GPIO pin 17 HIGH
```

The driver registers a table of C function pointers (`file_operations`).
The kernel calls the right one whenever userspace uses the device.

**The driver is NOT:**
- A userspace daemon or background process
- A library you link against
- A separate operating system

It is a `.ko` file (kernel object) loaded into the running kernel's
address space. It shares memory with the kernel itself.

---

## 3. Types of devices

Linux organises devices into three categories:

| Type | Example | Access pattern |
|------|---------|----------------|
| **Character** | serial port, keyboard, custom sensor | stream of bytes, no random seek |
| **Block** | hard drive, SSD, SD card | random-access fixed-size blocks, has a buffer cache |
| **Network** | Ethernet card, WiFi | packets, not a file at all |

These tutorials focus on **character devices** — the simplest kind and
the foundation of most embedded/hardware drivers.

---

## 4. How a character device comes to life

Here is the full sequence from `insmod` to `cat /dev/mydevice`:

```
Step 1 — Load the module
  insmod mydriver.ko
  └─► kernel calls mydriver_init()

Step 2 — Allocate a device number  (major:minor)
  alloc_chrdev_region(&dev_num, ...)
  └─► kernel assigns e.g. major=234, minor=0

Step 3 — Register the file_operations
  cdev_init(&cdev, &fops)
  cdev_add(&cdev, dev_num, 1)
  └─► kernel now knows: "for major 234, call these functions"

Step 4 — Create the /dev/ node
  class_create(...)        → /sys/class/myclass/
  device_create(...)       → tells udev to run mknod
  └─► udev creates /dev/mydevice  (crw------- 234, 0)

Step 5 — Userspace opens the device
  open("/dev/mydevice", O_RDWR)
  └─► VFS looks up major 234, finds your cdev, calls mydriver_open()

Step 6 — Read / Write
  read(fd, buf, n)   →  mydriver_read()
  write(fd, buf, n)  →  mydriver_write()

Step 7 — Unload
  rmmod mydriver
  └─► kernel calls mydriver_exit()
      everything is torn down in reverse order
```

---

## 5. The file_operations struct — the driver's vtable

This is the single most important data structure you will write:

```c
static const struct file_operations fops = {
    .owner          = THIS_MODULE,   // prevent unload while in use
    .open           = my_open,       // called on open()
    .release        = my_release,    // called on close()
    .read           = my_read,       // called on read()
    .write          = my_write,      // called on write()
    .unlocked_ioctl = my_ioctl,      // called on ioctl()
    .llseek         = my_llseek,     // called on lseek() (optional)
};
```

Fields you leave out default to `NULL`.  When userspace calls that
syscall on your device, it gets `-EINVAL` (invalid argument).

Think of it exactly like an interface or vtable in OOP:

```
Java interface Drawable { void draw(); }
                ↕
struct file_operations { ssize_t (*read)(...); ssize_t (*write)(...); ... }
```

---

## 6. The memory boundary — the most common bug

Inside your driver, you have access to kernel memory.
Userspace pointers passed via `read()` / `write()` / `ioctl()` point into
**a completely different address space**.

```c
// WRONG — will crash or silently corrupt memory
static ssize_t bad_read(struct file *f, char __user *buf, size_t n, loff_t *pos)
{
    char msg[] = "hello";
    memcpy(buf, msg, 5);    // ← buf is a userspace pointer, can't memcpy here
    return 5;
}

// CORRECT
static ssize_t good_read(struct file *f, char __user *buf, size_t n, loff_t *pos)
{
    char msg[] = "hello";
    if (copy_to_user(buf, msg, 5))   // validates pointer + handles page faults
        return -EFAULT;
    return 5;
}
```

`copy_to_user` / `copy_from_user` are not just convenience wrappers —
they handle:
- Validating that `buf` actually points into userspace (not faking a kernel address)
- Taking page faults safely (the page might be swapped out)
- Returning the number of bytes NOT copied so you can handle partial transfers

The `__user` annotation is not enforced by the C compiler — it is a hint
for the `sparse` static analysis tool, and a signal to the reader that
this pointer must not be dereferenced directly.

---

## 7. printk — logging from the kernel

The kernel has its own logging system, completely separate from `printf`.

```c
printk(KERN_INFO  "mydrv: device opened\n");
printk(KERN_ERR   "mydrv: DMA failed, error=%d\n", ret);
printk(KERN_DEBUG "mydrv: buffer head=%d tail=%d\n", head, tail);
```

Log levels (highest severity first):

```
KERN_EMERG    system is unusable
KERN_ALERT    action must be taken immediately
KERN_CRIT     critical conditions
KERN_ERR      error conditions          ← hardware failures
KERN_WARNING  warning conditions        ← unusual but recoverable
KERN_NOTICE   normal but significant
KERN_INFO     informational             ← normal operation
KERN_DEBUG    debug-level messages      ← verbose, usually off
```

**Where do they go?**

```bash
dmesg            # ring buffer — last ~512KB of kernel messages
dmesg -w         # live stream (like tail -f)
dmesg -l err     # filter by level
/var/log/kern.log  # persistent log (if rsyslog is running)
```

Modern kernels also expose `/dev/kmsg` and the `journalctl -k` interface.

---

## 8. Module lifecycle — init, runtime, exit

```
insmod ──► __init function ──► module is running ──► __exit function ──► rmmod
              │                                              │
              ▼                                              ▼
     allocate resources                           free every resource
     register callbacks                           in REVERSE order
     return 0 or error code
```

The `__init` and `__exit` macros are important:

```c
static int __init mydrv_init(void)  { ... }
static void __exit mydrv_exit(void) { ... }
```

- `__init`  — the function's code is placed in a special section; after
  the first call the kernel frees that memory
- `__exit`  — only included in loadable modules; if the driver is compiled
  into the kernel (`obj-y`) this function is never needed and is omitted

**The golden rule of exit:** every resource allocated in init must be
freed in exit, in reverse order, or you leak kernel memory permanently
until the next reboot.

```c
// init order:        A → B → C
// exit order: C → B → A

static int __init mydrv_init(void)
{
    circ_buf = kmalloc(1024, GFP_KERNEL);   // A
    alloc_chrdev_region(&dev_num, ...);      // B
    cdev_add(&my_cdev, ...);                 // C
    return 0;
}

static void __exit mydrv_exit(void)
{
    cdev_del(&my_cdev);                      // undo C
    unregister_chrdev_region(dev_num, 1);    // undo B
    kfree(circ_buf);                         // undo A
}
```

---

## 9. Concurrency — why you can't ignore it

Your driver can be called by **multiple processes simultaneously**.

Imagine two processes both calling `write()` on your device at the same time.
Without protection, both could read `head = 5`, both write a byte at index 5,
both increment head to 6 — and you lost one byte with no error.

Linux provides several primitives:

```
mutex        — sleep-based lock, use in process context (can sleep)
spinlock     — busy-wait lock,   use in interrupt context (cannot sleep)
atomic_t     — single-variable atomic ops (no lock needed for counters)
wait queue   — sleep until a condition is true, wake up from another context
```

For most character drivers, a single `mutex` protecting your data is enough:

```c
static DEFINE_MUTEX(my_mutex);

static ssize_t my_write(...)
{
    mutex_lock(&my_mutex);
    /* only one thread here at a time */
    head = (head + 1) % BUF_SIZE;
    mutex_unlock(&my_mutex);
    return n;
}
```

**Important:** never call a function that can sleep while holding a spinlock.
`kmalloc(GFP_KERNEL)`, `mutex_lock`, `copy_from_user` — all can sleep.
Inside an interrupt handler, you must use `GFP_ATOMIC` allocations and spinlocks.

---

## 10. The build system (kbuild)

Kernel modules use a specialised Makefile system called **kbuild**.

```makefile
obj-m += mydriver.o        # build as a loadable module

KDIR := /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules
```

What happens when you run `make`:

```
1. make enters the kernel source tree at KDIR
2. The kernel's top-level Makefile takes over
3. It reads your obj-m declaration from M=$(PWD)/Makefile
4. It compiles mydriver.c with the exact same flags used to build the kernel
5. It links mydriver.o into mydriver.ko
```

The `.ko` file contains:
- Your compiled object code
- A section called `.modinfo` with license, author, description
- Symbol information so the kernel can resolve references at load time
- A `vermagic` string that must match the running kernel — you can't load
  a module built for 5.15 into a 5.19 kernel

---

## 11. Start the Docker environment

```bash
# Build once
docker compose build

# Open an interactive shell (your Mac files are live inside)
docker compose run --rm driver-dev
```

Inside the container you are `root` on a real Linux kernel.
Every `insmod` loads into that kernel and every `dmesg` shows its output.

**Suggested first session (10 minutes):**

```bash
# Inside the container:
cd /workspace/drivers/01_hello_module

# 1. Look at the source
cat hello.c

# 2. Compile
make all
ls -lh hello.ko          # the compiled module
modinfo hello.ko         # metadata embedded in the binary
file hello.ko            # ELF relocatable, not an executable

# 3. Load
insmod hello.ko
lsmod | grep hello       # it is in the kernel now
dmesg | tail -3          # see the printk output

# 4. Unload
rmmod hello
dmesg | tail -3          # see the exit message

# 5. Try to see what is inside the .ko
readelf -S hello.ko | grep -E "\.text|\.modinfo|\.gnu"
```

Once this feels comfortable, move to lesson 2 (`02_char_device`) and
interact with a real `/dev/` node.

---

## 12. Checklist before moving to each lesson

Before starting lesson N, you should be able to answer these:

**Lesson 1 → 2**
- [ ] What does `module_init` do and when is it called?
- [ ] What is the difference between `KERN_INFO` and `KERN_ERR`?
- [ ] Why is `MODULE_LICENSE("GPL")` required?

**Lesson 2 → 3**
- [ ] What is a major number? What is a minor number?
- [ ] Why can't you use `memcpy` with a userspace pointer?
- [ ] What happens if `chardev_init` returns a non-zero value?

**Lesson 3 → 4**
- [ ] What problem does a wait queue solve?
- [ ] When would you use `GFP_ATOMIC` instead of `GFP_KERNEL`?
- [ ] What is the difference between a mutex and a spinlock?

**After lesson 4**
- [ ] What does `_IOR` vs `_IOW` encode in the ioctl command integer?
- [ ] Why do you need a shared header between driver and userspace?
- [ ] What does `-ENOTTY` mean and when should you return it?

---

## Quick reference card

```
insmod  <name>.ko      load a module
rmmod   <name>         unload a module
lsmod                  list loaded modules
modinfo <name>.ko      show module metadata
dmesg | tail -20       recent kernel messages
dmesg -w               live kernel log stream
ls -l /dev/<name>      inspect device file (c = character, b = block)
cat /proc/devices      list all registered major numbers
```
