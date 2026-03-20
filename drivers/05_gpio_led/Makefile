obj-m += gpio_led.o

# On the Pi, uname -r returns the correct version automatically.
# For cross-compilation from Mac, override: make KDIR=/path/to/rpi/headers
KDIR := /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

load:
	sudo insmod gpio_led.ko
	sudo dmesg | tail -5

unload:
	# Turn LED off before removing the module
	echo 0 | sudo tee /dev/gpio_led || true
	sudo rmmod gpio_led
	sudo dmesg | tail -3

# Quick blink test: on→off 5 times then leave off
blink:
	@for i in 1 2 3 4 5; do \
	    echo 1 | sudo tee /dev/gpio_led > /dev/null; sleep 0.3; \
	    echo 0 | sudo tee /dev/gpio_led > /dev/null; sleep 0.3; \
	done
	@echo "Blink test done"

test: load blink
	cat /dev/gpio_led   # should print 0
	$(MAKE) unload
