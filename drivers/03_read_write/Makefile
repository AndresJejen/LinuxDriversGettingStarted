obj-m += rw_driver.o
KDIR := /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

load:
	insmod rw_driver.ko

unload:
	rmmod rw_driver

test: load
	@echo "--- Write data to driver ---"
	echo "ping" > /dev/rwdev
	@echo "--- Read it back ---"
	cat /dev/rwdev
	dmesg | tail -10
	$(MAKE) unload
