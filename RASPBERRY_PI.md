# Raspberry Pi — Linux Driver Tutorial Setup

Everything you need to go from unboxed Pi to loading your first kernel module
and blinking a real LED from driver code.

---

## Hardware you need

| Item | Notes |
|------|-------|
| Raspberry Pi 4 (any RAM) | Pi 3B+ also works, same steps |
| microSD card, 16 GB+ | Class 10 / A1 rated |
| USB-C power supply (Pi 4) | Official one recommended — bad PSU = random crashes |
| LED (any colour) | 3 mm or 5 mm |
| 330 Ω resistor | Limits current to safe ~10 mA |
| 2× jumper wires (female-to-male) | Pi GPIO header → breadboard |
| Breadboard | Any size |
| Another computer (your Mac) | To flash the card and SSH in |

Optional but useful:

| Item | Notes |
|------|-------|
| USB-to-TTL serial cable | Debug boot problems without needing SSH |
| Ethernet cable | More reliable than Wi-Fi for first boot |

---

## Part 1 — Flash the OS

### 1.1 Download Raspberry Pi Imager

Download from the Raspberry Pi website and install it on your Mac.

### 1.2 Choose the right image

- **Device:** Raspberry Pi 4 (or your model)
- **OS:** Raspberry Pi OS Lite (64-bit)  ← no desktop, smaller, better for drivers
- **Storage:** your microSD card

### 1.3 Apply customisation settings (click the gear icon)

```
Hostname:        rpidriver
Username:        pi
Password:        (choose something)
Wi-Fi SSID:      (your network name)
Wi-Fi password:  (your Wi-Fi password)
Wi-Fi country:   US  (or your country code)
Enable SSH:      ✓  Use password authentication
```

Click **Save → Yes → Write**.

---

## Part 2 — First boot and SSH

### 2.1 Insert the card and power on

Wait ~60 seconds for first boot (it resizes the filesystem automatically).

### 2.2 Find the Pi on your network

```bash
# On your Mac — try hostname first (works if your router supports mDNS)
ping rpidriver.local

# If that fails, find the IP from your router admin page, or:
arp -a | grep -i 'b8:27\|dc:a6\|e4:5f\|d8:3a'  # Raspberry Pi MAC prefixes
```

### 2.3 SSH in

```bash
ssh pi@rpidriver.local
# accept the fingerprint, enter your password
```

You are now at a shell on the Pi.

### 2.4 Update and verify the kernel version

```bash
sudo apt update && sudo apt full-upgrade -y
uname -r
# example output: 6.6.51+rpt-rpi-v8
```

Write down that version string — you'll need it.

---

## Part 3 — Install build tools and kernel headers

```bash
sudo apt install -y \
    raspberrypi-kernel-headers \
    build-essential \
    git \
    bc \
    libelf-dev \
    bison \
    flex
```

### Verify the headers are in place

```bash
ls /lib/modules/$(uname -r)/build
# Should show: Makefile  Module.symvers  arch  include  scripts  ...
```

If that directory is empty or missing, the headers didn't install correctly.
Run `sudo apt install --reinstall raspberrypi-kernel-headers` and try again.

---

## Part 4 — Get the driver source onto the Pi

You have two options. Pick whichever feels more natural.

### Option A — Copy from your Mac with scp

```bash
# On your Mac, from the demo_drivers folder:
scp -r drivers/ pi@rpidriver.local:~/demo_drivers/
scp -r scripts/ pi@rpidriver.local:~/demo_drivers/
```

### Option B — Clone or rsync (live sync while you edit on Mac)

```bash
# One-time setup: install rsync on the Pi
sudo apt install -y rsync

# On your Mac — sync your local edits to the Pi every time you save:
# (run this in a separate terminal tab and leave it running)
fswatch -o ~/beitlab/demo_drivers/drivers | \
    xargs -I{} rsync -avz --exclude='*.ko' --exclude='*.o' \
    ~/beitlab/demo_drivers/drivers/ pi@rpidriver.local:~/demo_drivers/drivers/
```

> Install fswatch with `brew install fswatch`

---

## Part 5 — Build and load lesson 1

```bash
# On the Pi
cd ~/demo_drivers/drivers/01_hello_module
make all
```

Expected output:

```
make -C /lib/modules/6.6.51+rpt-rpi-v8/build M=... modules
  CC [M]  .../hello.o
  MODPOST .../Module.symvers
  CC [M]  .../hello.mod.o
  LD [M]  .../hello.ko
```

```bash
# Load
sudo insmod hello.ko

# Check the kernel log
dmesg | tail -5
# [  142.883412] hello: module loaded — welcome to the kernel!

# Inspect it
lsmod | grep hello
modinfo hello.ko

# Unload
sudo rmmod hello
dmesg | tail -3
# [  187.001234] hello: module unloaded — goodbye!
```

Work through lessons 2, 3, and 4 the same way. On the Pi, `sudo` is needed
for every `insmod` / `rmmod` because loading kernel code is a privileged operation.

---

## Part 6 — Lesson 5: blink a real LED from a driver

This is the reason to use real hardware.
The driver controls GPIO 17 (physical pin 11) directly from kernel code.

### 6.1 Wire the circuit

```
Pi GPIO header (top-left corner, pin 1 = 3.3V)

  Pin 1  [ 3.3V ] ──── not used
  Pin 2  [ 5V   ]
  Pin 3  [ GPIO2]
  ...
  Pin 11 [ GPIO17] ──── 330Ω resistor ──── LED anode (+)
  ...
  Pin 9  [ GND  ] ──── LED cathode (−) (flat side / shorter leg)
```

Schematic:

```
GPIO17 (pin 11) ──[ 330Ω ]──[ LED >|]── GND (pin 9)
```

> GPIO17 outputs 3.3 V. With 330 Ω: I = 3.3/330 ≈ 10 mA — safe for the Pi.

### 6.2 Build and load the GPIO driver

```bash
cd ~/demo_drivers/drivers/05_gpio_led
make all
sudo insmod gpio_led.ko
dmesg | tail -5
# gpio_led: LED on GPIO 17 is ON
```

### 6.3 Control the LED from userspace

```bash
# Turn LED on
echo 1 | sudo tee /dev/gpio_led

# Turn LED off
echo 0 | sudo tee /dev/gpio_led

# Read current state
cat /dev/gpio_led
# 1   (or 0)

# Blink 5 times from shell
for i in 1 2 3 4 5; do
    echo 1 | sudo tee /dev/gpio_led > /dev/null; sleep 0.3
    echo 0 | sudo tee /dev/gpio_led > /dev/null; sleep 0.3
done
```

---

## Part 7 — Useful Pi-specific commands

```bash
# Live kernel log stream
sudo dmesg -w

# Check GPIO pin state (userspace tool)
sudo apt install -y gpiod
gpioget gpiochip0 17        # read pin 17
gpioset gpiochip0 17=1      # set pin 17 high (bypasses your driver)

# CPU temperature (useful to verify the Pi is healthy)
vcgencmd measure_temp

# Kernel version details
uname -a
cat /proc/version

# List loaded modules
lsmod

# Show module dependencies
modinfo gpio_led.ko
```

---

## Part 8 — Iterating: edit on Mac, test on Pi

The fastest workflow once things are running:

**Terminal 1 (Mac) — auto-sync edits**

```bash
fswatch -o ~/beitlab/demo_drivers/drivers | \
    xargs -I{} rsync -avz --exclude='*.ko' --exclude='*.o' --exclude='*.mod*' \
    ~/beitlab/demo_drivers/drivers/ pi@rpidriver.local:~/demo_drivers/drivers/
```

**Terminal 2 (Pi) — rebuild and reload**

```bash
# Short alias — paste into ~/.bashrc on the Pi
reload() {
    local mod=$1
    local dir=$2
    sudo rmmod $mod 2>/dev/null
    make -C $dir all && sudo insmod $dir/$mod.ko && dmesg | tail -5
}

# Usage:
reload gpio_led ~/demo_drivers/drivers/05_gpio_led
```

---

## Troubleshooting

**`make` fails: No such file or directory` for the build path**

```bash
# Check what headers are installed
ls /lib/modules/
dpkg -l | grep raspi-kernel-headers

# Reinstall
sudo apt install --reinstall raspberrypi-kernel-headers
```

**`insmod: ERROR: could not insert module: Invalid module format`**

The `.ko` was compiled for a different kernel version than the one running.

```bash
uname -r                    # running kernel
modinfo hello.ko | grep ver # kernel the module was built for
# They must match — recompile after any kernel update
```

**`insmod: ERROR: could not insert module: Operation not permitted`**

```bash
sudo insmod ...   # you forgot sudo
```

**LED does not light up**

1. Check the circuit — LED polarity (flat side = cathode = GND)
2. Verify GPIO 17 is free: `gpioinfo gpiochip0 | grep 17`
3. Check dmesg for errors: `dmesg | grep gpio_led`
4. Test the LED with a direct voltage source to rule out a dead LED

**SSH connection refused after kernel update**

The Pi may need a reboot after `apt full-upgrade`:

```bash
sudo reboot
# wait ~30 seconds, then ssh again
```

---

## Pi vs Docker — when to use which

| | Docker on Mac | Raspberry Pi |
|---|---|---|
| Setup time | 5 min | 20 min |
| Edit-compile loop | Fast (bind mount) | Fast with rsync |
| Real hardware access | No | Yes (GPIO, I2C, SPI, UART) |
| Kernel panics affect… | Just the container | The Pi (reboot needed) |
| Cost | Free | ~$35–60 |
| Good for | Lessons 1–4 (concepts) | Lessons 5+ (hardware) |

Start with Docker to learn the concepts without risking hardware.
Move to the Pi when you want to touch real pins.
