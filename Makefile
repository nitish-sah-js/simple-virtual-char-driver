CC     ?= gcc
CFLAGS ?= -Wall -Wextra -O2
# Set LDFLAGS=-static to build self-contained programs (used by the test VM).

PROGRAMS = userspace/writer userspace/reader userspace/test_client tests/edge_tests

all: module user

module:
	$(MAKE) -C driver

user: $(PROGRAMS)

%: %.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

test: all
	bash tests/test_driver.sh

clean:
	rm -f $(PROGRAMS)
	$(MAKE) -C driver clean

.PHONY: all module user test clean
