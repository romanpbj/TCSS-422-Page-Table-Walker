# Makefile for a Linux kernel module (and the memtouch test program)
#
#   make            build the module for the running kernel, and memtouch
#   make clean      remove build files
#
# For Project 3, rename the directory to procReport, rename helloModule.c to
# procReport.c, and change the next line to:   obj-m += procReport.o
obj-m += procReport.o

KDIR ?= /lib/modules/$(shell uname -r)/build

all: module memtouch

module:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

memtouch: memtouch.c
	gcc -Wall -O2 -o memtouch memtouch.c

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -f memtouch

.PHONY: all module clean
