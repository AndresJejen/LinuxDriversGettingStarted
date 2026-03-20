# The kernel build system (kbuild) requires this exact variable name.
# obj-m means "build as a loadable module" (vs obj-y = built into kernel)
obj-m += hello.o

# KDIR points to the running kernel's headers/build tree.
# $(shell uname -r) expands to the kernel version string, e.g. "5.15.0-91-generic"
KDIR := /lib/modules/$(shell uname -r)/build
BUILD_DIR := $(PWD)/build

# Default target: build into BUILD_DIR to keep source tree clean.
all:
	mkdir -p $(BUILD_DIR)
	ln -sf $(PWD)/hello.c $(BUILD_DIR)/hello.c
	ln -sf $(PWD)/Makefile $(BUILD_DIR)/Makefile
	$(MAKE) -C $(KDIR) M=$(BUILD_DIR) modules

clean:
	rm -rf $(BUILD_DIR)

# Convenience targets (must be run as root)
load:
	insmod $(BUILD_DIR)/hello.ko

unload:
	rmmod hello

test: load
	dmesg | tail -5
	$(MAKE) unload
	dmesg | tail -5
