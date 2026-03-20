# Linux Device Driver Tutorial

Step-by-step introduction to writing Linux kernel drivers.
Each lesson builds on the previous one.

---

## How Linux drivers fit into the system

```
┌─────────────────────────────────────────────────────┐
│  Userspace (your programs)                          │
│   open()  read()  write()  ioctl()  close()         │
└──────────────────┬──────────────────────────────────┘
                   │  syscall (glibc wrapper)
┌──────────────────▼──────────────────────────────────┐
│  Virtual File System (VFS)                          │
│   /dev/mydevice  →  file_operations vtable          │
└──────────────────┬──────────────────────────────────┘
                   │  function pointers
┌──────────────────▼──────────────────────────────────┐
│  Your Kernel Module (.ko file)                      │
│   chardev_open()  chardev_read()  chardev_write()   │
└──────────────────┬──────────────────────────────────┘
                   │  hardware registers / memory-mapped I/O
┌──────────────────▼──────────────────────────────────┐
│  Hardware (GPIO, UART, SPI, I2C, PCIe, …)           │
└─────────────────────────────────────────────────────┘
```

A **character device** is exposed as a file (`/dev/something`).
Every `read()` / `write()` / `ioctl()` call from userspace flows through the
`file_operations` table you register.

---

## Setup A — Docker on your Mac (recommended to start)

### Prerequisites

```
brew install docker
# Open Docker Desktop and make sure it is running
```

### 1. Build the container image

```bash
docker compose build
```

> On Apple Silicon, Docker Desktop automatically emulates x86-64 Linux.
> The kernel version running inside is the same one that built the Ubuntu image.

### 2. Open an interactive shell

```bash
docker compose run --rm driver-dev
```

You are now root inside a Linux container with kernel headers installed.

### 3. Build and test a lesson

```bash
# Inside the container:
cd /workspace/drivers/01_hello_module
make all          # compile hello.ko
make load         # insmod hello.ko
dmesg | tail -5   # see the printk output
make unload       # rmmod hello
```

### 4. Run all lessons automatically

```bash
# Still inside the container (or use the test service):
docker compose run --rm driver-test

# Or manually:
/workspace/scripts/run_tests.sh
```

### Workflow loop

```
Edit .c on your Mac  →  save  →  make all inside container  →  make test
```

The `./drivers` folder is bind-mounted, so edits on your Mac are instantly
visible inside the container.

---

## Setup B — Raspberry Pi (closer to real hardware)

A Pi is ideal because:
- You can toggle real GPIO pins from your driver
- The ARM kernel is small enough to compile on the Pi itself
- Cheap, always-on Linux box to experiment on

### Hardware

| Component | Link |
|-----------|------|
| Raspberry Pi 4 (2 GB+) | Any vendor |
| microSD card (16 GB+) | Samsung Endurance |
| LED + 330 Ω resistor | For GPIO demos |

### 1. Flash Raspberry Pi OS Lite (64-bit)

Use the Raspberry Pi Imager. Enable SSH in the settings.

### 2. SSH in and install build tools

```bash
ssh pi@raspberrypi.local
sudo apt update && sudo apt install -y raspberrypi-kernel-headers build-essential git
```

### 3. Cross-compile from your Mac (optional, faster)

```bash
# On your Mac:
brew install aarch64-unknown-linux-gnu  # cross toolchain
export ARCH=arm64
export CROSS_COMPILE=aarch64-unknown-linux-gnu-
export KDIR=/path/to/rpi-kernel-headers

make -C drivers/01_hello_module KDIR=$KDIR
scp drivers/01_hello_module/hello.ko pi@raspberrypi.local:~
```

### 4. Load on the Pi

```bash
ssh pi@raspberrypi.local
sudo insmod ~/hello.ko
dmesg | tail -5
sudo rmmod hello
```

---

## Lesson overview

| # | Directory | Concepts | Analogy |
|---|-----------|----------|---------|
| 1 | `01_hello_module` | `module_init/exit`, `printk`, `MODULE_*` | Saying "hello" when you walk into a room |
| 2 | `02_char_device`  | major/minor numbers, `file_operations`, `/dev/` nodes | Opening a shop window that people can talk through |
| 3 | `03_read_write`   | `kmalloc`, circular buffer, `mutex`, wait queues, blocking I/O | A conveyor belt sushi restaurant with a bell |
| 4 | `04_ioctl`        | `_IO/_IOR/_IOW/_IOWR`, control commands, shared header | A remote control with labeled buttons |
| 5 | `05_gpio_led`     | `gpio_request`, `gpio_set_value`, hardware GPIO control | Flipping a real light switch from software |

---

## Lesson 1 — Hello, Kernel!

**Files:** `drivers/01_hello_module/hello.c`

The absolute minimum kernel module. This is your "Hello, World!" but inside the Linux kernel.

### Analogy: Walking into a room

Think of a kernel module like a **guest entering a building**:
- **`insmod`** = the guest walks in and announces "I'm here!" (`module_init`)
- **`rmmod`** = the guest says "I'm leaving!" and walks out (`module_exit`)
- **`dmesg`** = the building's security camera log where you check what happened

The kernel is the building. It doesn't run your code until you explicitly load your module into it.

### How it works

```c
static int __init hello_init(void)
{
    printk(KERN_INFO "hello: module loaded!\n");
    return 0;
}
module_init(hello_init);
```

### Key concepts explained

| Concept | What it does | Plain English |
|---------|-------------|---------------|
| `__init` | Marks the function as "throw away after first call" | Like a setup crew that leaves after the event starts — saves memory |
| `__exit` | Marks the cleanup function (not needed if built-in) | The teardown crew that only comes when the event is over |
| `printk` | Kernel's version of `printf` | Writes to the kernel's diary (`dmesg`), not to your terminal |
| `KERN_INFO` | Log level prefix | Like labeling a note as "FYI" vs "URGENT" vs "DEBUG" |
| `MODULE_LICENSE("GPL")` | Declares the license | The kernel **refuses** to let you use GPL-only functions unless you declare GPL |
| `module_init()` | Registers your init function | Tells the kernel "call this function when someone runs `insmod`" |
| `module_exit()` | Registers your cleanup function | Tells the kernel "call this function when someone runs `rmmod`" |

### Log levels (from least to most severe)

```
KERN_DEBUG   → developer noise (hidden by default)
KERN_INFO    → general information
KERN_NOTICE  → normal but noteworthy
KERN_WARNING → something might be wrong
KERN_ERR     → something IS wrong
KERN_CRIT    → critical failure
KERN_ALERT   → action must be taken immediately
KERN_EMERG   → system is unusable
```

### Commands

```bash
cd drivers/01_hello_module
make all                            # compile hello.ko
sudo insmod hello.ko                # load into kernel → hello_init() runs
dmesg | tail -3                     # → "hello: module loaded — welcome to the kernel!"
cat /proc/modules | grep hello      # confirm module is listed
lsmod | grep hello                  # another way to see loaded modules
modinfo hello.ko                    # shows license, author, description, version
sudo rmmod hello                    # unload from kernel → hello_exit() runs
dmesg | tail -3                     # → "hello: module unloaded — goodbye!"
```

### What the build produces

```
hello.c        →  (kbuild compiles)  →  hello.ko
                                          ↑
                                     Kernel Object file — a relocatable ELF
                                     binary that the kernel can load at runtime
```

### Example: what you see in practice

```
$ sudo insmod hello.ko
$ dmesg | tail -2
[  142.567890] hello: module loaded — welcome to the kernel!
$ sudo rmmod hello
$ dmesg | tail -2
[  145.123456] hello: module unloaded — goodbye!
```

---

## Lesson 2 — Character Device

**Files:** `drivers/02_char_device/chardev.c`

Creates `/dev/chardev` — a file that your programs can read from and write to, but instead of reading a disk, they talk directly to your kernel code.

### Analogy: A shop window

Imagine your driver is a **shopkeeper behind a window**:
- The window is `/dev/chardev` — the only way customers (userspace programs) can interact
- The **menu board** is `file_operations` — it lists what the shop offers (read, write, open, close)
- The **shop number** is the major:minor number — how the mall (kernel) routes customers to the right shop
- `copy_to_user` = the shopkeeper passes an item through the window to the customer
- `copy_from_user` = the customer passes an order through the window to the shopkeeper

You can't just reach behind the window (dereference a userspace pointer in kernel space) — you'll get thrown out (kernel panic)!

### The registration flow (step by step)

```
alloc_chrdev_region()   →  "Hey kernel, give me a shop number" (major:minor)
cdev_init(&cdev, &fops) →  "Here's my menu of what I can do" (attach callbacks)
cdev_add(&cdev, ...)    →  "Register me in the directory" (kernel's cdev list)
class_create(...)       →  "Create a category sign" (/sys/class/chardev_class/)
device_create(...)      →  "Put my name on the door" (udev creates /dev/chardev)
```

### Major vs Minor numbers

```
ls -l /dev/chardev
crw------- 1 root root 234, 0  ...
                             ↑   ↑
                           major minor
```

- **Major** = which driver handles this device (like a street address)
- **Minor** = which specific device this driver manages (like an apartment number)

One driver can manage multiple devices (e.g., `/dev/ttyS0`, `/dev/ttyS1` share the same major, different minors).

### The file_operations vtable

This is a **lookup table of function pointers**. When userspace calls `read()`, the kernel looks up `.read` in this table and calls your function:

```c
static const struct file_operations fops = {
    .owner   = THIS_MODULE,       // prevents unloading while in use
    .open    = chardev_open,      // open("/dev/chardev", ...) → this function
    .release = chardev_release,   // close(fd)                 → this function
    .read    = chardev_read,      // read(fd, buf, n)          → this function
    .write   = chardev_write,     // write(fd, buf, n)         → this function
};
```

Fields you don't set default to `NULL`, and the kernel returns `-EINVAL` to the caller for those operations.

### Kernel ↔ Userspace memory boundary

```
Userspace address space          Kernel address space
───────────────────────          ────────────────────
   char buf[64];                    char kbuf[64];
        │                                │
        └──── copy_to_user(buf, kbuf, n) ┘   (kernel → user, for read)
        └──── copy_from_user(kbuf, buf, n)    (user → kernel, for write)
```

**Why can't the kernel just use the pointer directly?**
Userspace and kernel have **separate address spaces**. Address `0x7fff1234` in userspace
is NOT the same physical memory as `0x7fff1234` in kernel space. `copy_to_user`/`copy_from_user`:
1. Translate the virtual address to the correct physical page
2. Check that the pointer actually belongs to userspace (security!)
3. Handle the case where the page is swapped to disk (page fault)

### Commands

```bash
cd drivers/02_char_device
make all && sudo make load

# Read the default message:
cat /dev/chardev                    # → "Hello from the kernel!"

# Write a new message:
echo "new message" > /dev/chardev

# Read it back:
cat /dev/chardev                    # → "new message"

# See what happened inside the kernel:
dmesg | tail -10

# Check the device file:
ls -l /dev/chardev                  # shows major:minor numbers
cat /proc/devices | grep chardev    # shows registered major number

sudo make unload
```

### Example: what you see in practice

```
$ cat /dev/chardev
Hello from the kernel!
$ echo "I wrote this from userspace" > /dev/chardev
$ cat /dev/chardev
I wrote this from userspace
$ dmesg | tail -4
[  200.111] chardev: opened by PID 1234
[  200.112] chardev: sent 23 bytes to userspace
[  200.150] chardev: received 27 bytes: "I wrote this from userspace"
[  200.151] chardev: closed
```

---

## Lesson 3 — Circular Buffer + Blocking I/O

**Files:** `drivers/03_read_write/rw_driver.c`

Implements a **pipe-like device** using a kernel circular buffer. Data written by one process can be read by another — like the `|` pipe in your shell, but as a device file.

### Analogy: Conveyor belt sushi restaurant

Imagine a **conveyor belt sushi restaurant**:
- The **conveyor belt** is the circular buffer — it goes around in a circle, has limited space
- The **chef** (writer process) places sushi plates on the belt at the `head` position
- The **customer** (reader process) picks up plates from the `tail` position
- If the belt is **empty**, the customer sits and waits (blocking read via wait queue) rather than constantly asking "is there food yet?" (polling)
- If the belt is **full**, the chef waits until the customer takes a plate (blocking write)
- The **bell** is `wake_up_interruptible()` — the chef rings it when new food is ready, waking the sleeping customer
- The **mutex** is like a "one person at the belt at a time" rule — prevents two chefs from placing sushi at the same spot

### Circular buffer mechanics

```
 head (write position)
  ↓
[ d | a | t | a |   |   |   |   ]   capacity = 8, count = 4
                 ↑
              tail (read position)

After write("xy"):
[ d | a | t | a | x | y |   |   ]   count = 6, head moved right
                             ↑ head

After read(4):
[ d | a | t | a | x | y |   |   ]   count = 2, tail moved right
                 ↑ tail (consumed d,a,t,a)

Wrapping around (this is why it's "circular"):
[   |   |   |   | x | y | n | e ]   head wraps to index 0
  ↑ head                    ↑ tail
[ w |   |   |   | x | y | n | e ]   after writing "w"
      ↑ head
```

The key formula: `next_position = (current_position + 1) % BUF_SIZE` — the modulo operator makes it wrap around.

### Wait queues — blocking I/O

**The problem:** What should `read()` do when the buffer is empty?

| Approach | How it works | Downside |
|----------|-------------|----------|
| Return `-EAGAIN` | Tell userspace "nothing here, try later" | Userspace must poll in a loop |
| Spin-wait | `while (count == 0) {}` | Burns 100% CPU doing nothing |
| **Wait queue** | Sleep until woken up | None — this is the right answer |

```c
// In read(): sleep until data arrives (or Ctrl-C interrupts)
wait_event_interruptible(read_q, count > 0);

// In write(): after putting data in the buffer, ring the bell
wake_up_interruptible(&read_q);
```

**What "interruptible" means:** If the user presses Ctrl-C while waiting, the function returns `-ERESTARTSYS` instead of hanging forever. Always use the interruptible variant unless you have a very good reason not to.

### Mutex — mutual exclusion

**The problem:** Two processes writing at the same time could corrupt `head`/`tail`/`count`.

```c
DEFINE_MUTEX(buf_mutex);

mutex_lock(&buf_mutex);       // "I'm using the buffer, everyone else wait"
/* ... safely modify head/tail/count ... */
mutex_unlock(&buf_mutex);     // "I'm done, next person can go"
```

Think of it like a **bathroom lock** — only one person inside at a time. If someone else tries the door, they wait until you unlock it.

### O_NONBLOCK support

By default, `read()` blocks (sleeps) when no data is available. But if the file is opened with `O_NONBLOCK`, the driver returns `-EAGAIN` immediately instead:

```bash
# Blocking (default) — hangs until data arrives:
cat /dev/rwdev

# Non-blocking — returns immediately with an error if empty:
cat /dev/rwdev  # (internally opened with O_NONBLOCK by some programs)
```

### kmalloc vs vmalloc

| | `kmalloc` | `vmalloc` |
|---|-----------|-----------|
| Memory | Physically contiguous | Virtually contiguous |
| Max size | ~4 MB | Virtually unlimited |
| DMA safe | Yes | No |
| Speed | Faster | Slower |
| Use for | Small buffers, DMA | Large buffers |

This driver uses `kmalloc(1024, GFP_KERNEL)`:
- `1024` = 1 KB buffer (well within kmalloc's limits)
- `GFP_KERNEL` = "normal allocation, can sleep if needed" (use `GFP_ATOMIC` in interrupt context where sleeping is forbidden)

### Commands

```bash
cd drivers/03_read_write
make all && sudo make load

# Basic write and read:
echo -n "hello kernel" > /dev/rwdev    # write 12 bytes into the buffer
cat /dev/rwdev                         # read them back — "hello kernel"

# Test blocking I/O (this is the interesting part):
cat /dev/rwdev &                       # starts reading in background — BLOCKS (buffer empty)
# [1] 1234                             # shell shows the background PID
echo "wake up!" > /dev/rwdev           # write data → wakes the sleeping reader
# wake up!                             # the background cat prints and exits

# Fill the buffer to test write blocking:
dd if=/dev/urandom bs=1024 count=1 > /dev/rwdev   # fill the 1024-byte buffer
# Next write would block until someone reads...

# Check the kernel log:
dmesg | tail -10

sudo make unload
```

### Example: what you see in practice

```
$ echo -n "test data" > /dev/rwdev
$ cat /dev/rwdev
test data
$ cat /dev/rwdev &         # blocks — buffer is now empty
[1] 5678
$ echo "hello" > /dev/rwdev
hello                       # background cat wakes up, prints, exits
[1]+  Done    cat /dev/rwdev
```

---

## Lesson 4 — ioctl (I/O Control)

**Files:** `drivers/04_ioctl/ioctl_driver.c`, `ioctl_cmds.h`, `test_ioctl.c`

ioctl is the **escape hatch** for control operations that don't fit the read/write model. Reading and writing move data. ioctl sends **commands**.

### Analogy: A remote control

Think of your driver as a **TV**:
- `read()` = watching the screen (getting data out)
- `write()` = using the keyboard to type a search (sending data in)
- `ioctl()` = pressing **buttons on the remote** — change channel, adjust volume, toggle subtitles

Each button on the remote has a **unique code** (the ioctl command number), and some buttons need extra info (like which channel number to go to).

### Real-world ioctl examples

You use ioctl every day without knowing it:

| Device | ioctl command | What it does |
|--------|--------------|-------------|
| Terminal (`/dev/tty`) | `TIOCGWINSZ` | Get terminal window size (rows, cols) |
| Hard disk (`/dev/sda`) | `BLKGETSIZE` | Get disk size in sectors |
| Network (`eth0`) | `SIOCGIFADDR` | Get the IP address |
| Sound card | `SNDCTL_DSP_SPEED` | Set audio sample rate |

### Command encoding

Each ioctl command is a **32-bit integer** that packs 4 pieces of info:

```c
#define IOCTL_GET_CONFIG  _IOR('D', 0, struct driver_config)
//                              │    │         │
//                              │    │         └─ data size (encoded automatically)
//                              │    └─ command number (0, 1, 2, ...)
//                              └─ magic byte ('D' for our Driver)
```

| Macro | Direction | When to use |
|-------|-----------|-------------|
| `_IO(type, nr)` | No data | Simple commands like "reset" |
| `_IOR(type, nr, datatype)` | Driver → User | "Give me the current config" |
| `_IOW(type, nr, datatype)` | User → Driver | "Here's a new config" |
| `_IOWR(type, nr, datatype)` | Both ways | "Transform this data and give it back" |

**Why encode the size?** So the kernel can validate the argument **before** your handler runs. If userspace passes the wrong struct size, the kernel catches the mismatch.

### Shared header pattern

`ioctl_cmds.h` is used by **both** the kernel module and the userspace test program. The `#ifdef __KERNEL__` guard picks the right headers:

```c
#ifdef __KERNEL__
#include <linux/ioctl.h>   // kernel's ioctl macros
#else
#include <sys/ioctl.h>     // userspace (glibc) ioctl macros
#endif

struct driver_config {
    int speed;     // baud rate (simulated)
    int parity;    // 0=none, 1=odd, 2=even
    int debug;     // debug verbosity level
};

#define IOCTL_GET_CONFIG    _IOR ('D', 0, struct driver_config)  // read config
#define IOCTL_SET_CONFIG    _IOW ('D', 1, struct driver_config)  // write config
#define IOCTL_SET_DEBUG     _IOW ('D', 2, int)                   // set one field
#define IOCTL_GET_MSG_COUNT _IO  ('D', 3)                        // no data
#define IOCTL_RESET         _IO  ('D', 4)                        // no data
```

This guarantees both sides agree on command numbers and struct layouts. If you change the struct in the header, both sides recompile with the same layout.

### The ioctl handler

```c
static long ioctl_handler(struct file *file, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case IOCTL_GET_CONFIG:
        copy_to_user((void __user *)arg, &current_config, sizeof(...));
        break;
    case IOCTL_SET_CONFIG:
        copy_from_user(&cfg, (void __user *)arg, sizeof(...));
        current_config = cfg;
        break;
    case IOCTL_RESET:
        /* no arg needed — just reset to defaults */
        break;
    default:
        return -ENOTTY;   // "I don't recognize this command"
    }
}
```

**Why `-ENOTTY`?** Historical accident. The name means "not a typewriter" and dates back to when ioctl was only used on terminal devices. It now means "unsupported ioctl command."

### How userspace calls it

The test program (`test_ioctl.c`) shows the userspace side:

```c
int fd = open("/dev/ioctldev", O_RDWR);

// Read config from driver:
struct driver_config cfg;
ioctl(fd, IOCTL_GET_CONFIG, &cfg);
printf("speed=%d\n", cfg.speed);    // → 9600

// Change config:
cfg.speed = 115200;
ioctl(fd, IOCTL_SET_CONFIG, &cfg);

// Simple command, no data:
ioctl(fd, IOCTL_RESET);
```

### Commands

```bash
cd drivers/04_ioctl
make all && sudo make load

# Run the test program:
./test_ioctl
# Current config: speed=9600  parity=0  debug=0
# Set config:     speed=115200 parity=1  debug=2
# Message count:  2
# After reset:    speed=9600  parity=0  debug=0

# Check what the kernel saw:
dmesg | tail -15

sudo make unload
```

### Example: what you see in practice

```
$ ./test_ioctl
Current config: speed=9600  parity=0  debug=0
Set config: speed=115200  parity=1  debug=2
Message count: 2
After reset:   speed=9600  parity=0  debug=0
Done.
$ dmesg | tail -6
[  300.111] ioctldev: GET_CONFIG speed=9600 parity=0 debug=0
[  300.112] ioctldev: SET_CONFIG speed=115200 parity=1 debug=2
[  300.113] ioctldev: write, message_count=1
[  300.114] ioctldev: write, message_count=2
[  300.115] ioctldev: reset to defaults
[  300.116] ioctldev: GET_CONFIG speed=9600 parity=0 debug=0
```

---

## Lesson 5 — GPIO LED Driver (Raspberry Pi)

**Files:** `drivers/05_gpio_led/gpio_led.c`

This is where software meets the physical world. This driver controls a **real LED** wired to the Raspberry Pi's GPIO pin 17.

### Analogy: A light switch controlled by software

Imagine your house has a light switch that's **connected to your computer**:
- `echo 1 > /dev/gpio_led` = flip the switch ON (3.3V flows through the LED)
- `echo 0 > /dev/gpio_led` = flip the switch OFF (0V, no current)
- `cat /dev/gpio_led` = check if the switch is currently on or off

The driver is the **middleman** between your shell command and the physical voltage on the pin.

### Hardware setup

```
Raspberry Pi GPIO Header
========================

Pin 11 (GPIO 17) ──[ 330 Ohm Resistor ]──[ LED + (long leg) ]──[ LED - (short leg) ]── Pin 9 (GND)

How current flows when GPIO 17 = HIGH (3.3V):
  3.3V → resistor (limits current to ~10mA) → LED (lights up!) → GND (0V)

When GPIO 17 = LOW (0V):
  0V → resistor → LED → GND (0V)  ... no voltage difference = no current = LED off
```

**Why 330 Ohm?** An LED needs ~10-20mA. GPIO outputs 3.3V. Ohm's law: R = V/I = 3.3V / 0.01A = 330 Ohm. Without the resistor, too much current flows and you fry the LED (or worse, the Pi's GPIO pin).

### GPIO numbering: BCM vs Physical

```
Physical pin layout (looking at the Pi with USB ports at the bottom):

          3V3  (1) (2)  5V
  GPIO 2  SDA  (3) (4)  5V
  GPIO 3  SCL  (5) (6)  GND
  GPIO 4       (7) (8)  GPIO 14
          GND  (9) (10) GPIO 15
  GPIO 17     (11) (12) GPIO 18     ← We use pin 11 = BCM GPIO 17
               ...
```

Linux uses **BCM (Broadcom) numbers**, not physical pin numbers. `GPIO_LED_PIN = 17` means BCM GPIO 17, which is physical pin 11. Run `pinout` on your Pi to see the full map.

### The GPIO lifecycle

```
gpio_request(17, "gpio_led")       →  "I'm claiming pin 17, label it 'gpio_led'"
                                       (fails with -EBUSY if already taken)

gpio_direction_output(17, 0)       →  "Configure pin 17 as OUTPUT, start LOW"
                                       (must set direction before driving the pin)

gpio_set_value(17, 1)              →  "Drive pin 17 HIGH (3.3V)" → LED turns ON
gpio_set_value(17, 0)              →  "Drive pin 17 LOW  (0V)"   → LED turns OFF

gpio_get_value(17)                 →  "What's the current state?" → returns 0 or 1

gpio_free(17)                      →  "I'm done, release pin 17 for others"
                                       (ALWAYS do this in module_exit!)
```

### The write handler — where electrons move

```c
static ssize_t led_write(struct file *file, const char __user *buf,
                          size_t count, loff_t *ppos)
{
    // 1. Copy the byte from userspace ("0" or "1")
    copy_from_user(kbuf, buf, count);

    // 2. Parse: ASCII '1' (0x31) → integer 1, '0' (0x30) → integer 0
    if (kbuf[0] == '1') new_state = 1;
    else if (kbuf[0] == '0') new_state = 0;
    else return -EINVAL;    // reject "hello", "2", etc.

    // 3. THIS LINE ACTUALLY MOVES ELECTRONS:
    gpio_set_value(GPIO_LED_PIN, new_state);
    //              ↑ pin 17       ↑ 1=3.3V, 0=0V
}
```

### Commands

```bash
cd drivers/05_gpio_led
make all && sudo make load

# Turn the LED on:
echo 1 | sudo tee /dev/gpio_led     # LED lights up!

# Turn it off:
echo 0 | sudo tee /dev/gpio_led     # LED goes dark

# Check current state:
cat /dev/gpio_led                    # prints "1" or "0"

# Blink test (if Makefile has the blink target):
sudo make blink                      # toggles LED on and off repeatedly

# See kernel log:
dmesg | tail -5
# gpio_led: LED ON
# gpio_led: LED OFF

sudo make unload                     # LED turns off, GPIO released
```

### Example: Blink from the command line

```bash
# A simple blink loop (no driver changes needed):
while true; do
    echo 1 | sudo tee /dev/gpio_led
    sleep 0.5
    echo 0 | sudo tee /dev/gpio_led
    sleep 0.5
done
```

### Why not just use /sys/class/gpio?

You *can* control GPIOs directly from userspace via sysfs:

```bash
echo 17 > /sys/class/gpio/export
echo out > /sys/class/gpio/gpio17/direction
echo 1 > /sys/class/gpio/gpio17/value
```

But writing a driver gives you:
- **Custom logic** — validation, state tracking, hardware-specific sequences
- **Proper cleanup** — GPIO is always freed when the module unloads
- **Access control** — file permissions on `/dev/gpio_led`
- **A foundation** — real drivers do much more (interrupts, timers, DMA, PWM)

### Debugging GPIO on the Pi

```bash
# See all claimed GPIOs and their state:
cat /sys/kernel/debug/gpio

# Check if your driver owns pin 17:
cat /sys/kernel/debug/gpio | grep gpio_led

# Full pinout diagram:
pinout
```

---

## Common kernel debugging tips

```bash
# Live kernel log stream
dmesg -w

# Find your module
lsmod | grep <name>
cat /proc/modules

# Device files
ls -l /dev/<name>
cat /proc/devices   # lists all major numbers

# Module info
modinfo <name>.ko
```

### Error codes to know

| Code | Meaning |
|------|---------|
| `-ENOMEM` | Out of memory (kmalloc failed) |
| `-EFAULT` | Bad userspace address (copy_to/from_user) |
| `-EINVAL` | Invalid argument |
| `-ENODEV` | Device not found |
| `-EBUSY`  | Device already in use |
| `-EAGAIN` | Try again (non-blocking I/O, nothing ready) |
| `-ENOTTY` | Unknown ioctl command |
| `-ERESTARTSYS` | Signal interrupted a wait queue |

---

## Next steps

Once comfortable with all five lessons, explore:

1. **Platform drivers** — talk to SoC peripherals via device tree (Pi GPIO)
2. **I2C / SPI drivers** — common bus protocols for sensors
3. **Interrupt handlers** — `request_irq()`, top-half vs bottom-half
4. **DMA** — zero-copy transfers between hardware and memory
5. **proc / sysfs** — expose driver state as virtual files
6. **Netfilter / network drivers** — packet filtering hooks

### Recommended reading

- *Linux Device Drivers, 3rd ed.* (Corbet, Rubini, Kroah-Hartman) — free PDF online
- `Documentation/` inside the Linux kernel source tree
- kernel.org/doc/html/latest/
