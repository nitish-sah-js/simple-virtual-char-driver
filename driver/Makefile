# Kbuild reads this line: build simple_char.c as a loadable module.
obj-m += simple_char.o

# Build directory of the running kernel. Override with: make KDIR=/path
KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean

.PHONY: all clean
