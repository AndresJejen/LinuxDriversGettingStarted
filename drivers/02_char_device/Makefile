obj-m += chardev.o

KDIR := /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

load:
	insmod chardev.ko

unload:
	rmmod chardev

# Quick smoke test — load, read, write, read again, unload
test: load
	@echo "--- Reading initial message ---"
	cat /dev/chardev
	@echo "--- Writing new message ---"
	echo "Driver says hi!" > /dev/chardev
	@echo "--- Reading back ---"
	cat /dev/chardev
	@echo "--- Kernel log ---"
	dmesg | tail -10
	$(MAKE) unload
