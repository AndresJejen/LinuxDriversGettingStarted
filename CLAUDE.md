# CLAUDE.md

## Project Overview

Linux device driver tutorial — a progressive, 5-lesson series teaching kernel module development on Raspberry Pi. Each lesson builds on the previous one, from a basic hello-world module to a GPIO LED driver controlling real hardware.

## Architecture

```
demo_drivers/
├── drivers/
│   ├── 01_hello_module/   # Lesson 1: minimal kernel module (printk, module_init/exit)
│   ├── 02_char_device/    # Lesson 2: character device (/dev/chardev, file_operations, major/minor)
│   ├── 03_read_write/     # Lesson 3: circular buffer, mutex, wait queues, blocking I/O
│   ├── 04_ioctl/          # Lesson 4: ioctl commands, shared kernel/userspace header
│   └── 05_gpio_led/       # Lesson 5: GPIO LED driver (BCM GPIO 17, physical pin 11)
└── scripts/
    └── run_tests.sh       # Automated smoke tests for lessons 1–4
```

## Hardware

- Raspberry Pi 4 (2 GB+) running Raspberry Pi OS Lite 64-bit
- microSD card (16 GB+)
- LED + 330 Ω resistor wired to GPIO 17 (pin 11) → GND (pin 9) for lesson 5

## Language & Tools

- **Language:** C (Linux kernel module style)
- **Build system:** kbuild (kernel's own Makefile system via `obj-m`)
- **Required packages:** `raspberrypi-kernel-headers build-essential git`

## Build & Run

All compilation and loading happens on the Raspberry Pi.

```bash
# Install build tools
sudo apt update && sudo apt install -y raspberrypi-kernel-headers build-essential git

# Build and test a single lesson:
cd drivers/01_hello_module
make all          # compile .ko
sudo insmod hello.ko
dmesg | tail -5   # verify
sudo rmmod hello

# Run all automated tests (lessons 1–4):
sudo ./scripts/run_tests.sh
```

## Cross-Compilation (from macOS, optional)

```bash
brew install aarch64-unknown-linux-gnu
export ARCH=arm64 CROSS_COMPILE=aarch64-unknown-linux-gnu-
make -C drivers/01_hello_module KDIR=/path/to/rpi-kernel-headers
scp drivers/01_hello_module/hello.ko pi@raspberrypi.local:~
```

## Per-Lesson Makefile Targets

Each lesson Makefile supports: `all`, `clean`, `load`, `unload`, `test`. Lesson 05 also has `blink`.

## Key Conventions

- Each driver .c file starts with a block comment explaining the lesson's concepts
- `class_create(THIS_MODULE, ...)` API is used (kernel < 6.4 style)
- All drivers use dynamic major number allocation via `alloc_chrdev_region()`
- Teardown in `__exit` functions reverses the init order
- Lesson 04 uses a shared header (`ioctl_cmds.h`) with `#ifdef __KERNEL__` guard for kernel/userspace compatibility
- Lesson 05 uses the legacy `gpio_request`/`gpio_set_value` API (works on Pi OS)

## Testing

`scripts/run_tests.sh` covers lessons 1–4. It compiles, loads, exercises the device, and unloads each module. Must run as root. Lesson 05 requires the LED circuit wired up — test with `make blink`.
