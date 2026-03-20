obj-m += ioctl_driver.o
KDIR := /lib/modules/$(shell uname -r)/build

all: module userspace

module:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

userspace:
	gcc -Wall -o test_ioctl test_ioctl.c

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f test_ioctl

load:
	insmod ioctl_driver.ko

unload:
	rmmod ioctl_driver

test: load userspace
	./test_ioctl
	dmesg | tail -15
	$(MAKE) unload
