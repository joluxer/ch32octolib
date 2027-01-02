# Simulator to test minichlink with a real gdb, see README.rst.

MINICHLINK := ..
BLINK := ../../examples/blink
PREFIX ?= riscv64-unknown-elf
GDB ?= gdb-multiarch

SOURCES := $(addprefix $(MINICHLINK)/, minichlink.c pgm-wch-linke.c pgm-wch-isp.c pgm-esp32s2-ch32xx.c nhc-link042.c \
	ardulink.c serial_dev.c pgm-b003fun.c minichgdb.c chips.c ch5xx.c http/cnsslclient.c http/cnhttpclient.c \
	http/cnhttpcommon.c)

CFLAGS := -O1 -g -w -DCH32V003 -DMINICHLINK -I$(MINICHLINK) $(shell pkg-config --cflags libusb-1.0)
LDLIBS := -lpthread -lusb-1.0 -ludev

all : minichlink-sim blink.bin

# sim.c defines the functions of libusb that minichlink needs for the LinkE, these replace the library.
minichlink-sim : sim.c $(SOURCES) $(wildcard $(MINICHLINK)/*.h)
	$(CC) $(CFLAGS) -o $@ sim.c $(SOURCES) $(LDLIBS)

blink.elf : $(BLINK)/blink.c
	$(MAKE) -C $(BLINK) blink.elf PREFIX=$(PREFIX)
	cp $(BLINK)/blink.elf $@

blink.bin : blink.elf
	$(PREFIX)-objcopy -O binary -j .init -j .text $< $@.short
	head -c 16384 /dev/zero | tr '\0' '\377' > $@
	dd if=$@.short of=$@ conv=notrunc status=none
	rm $@.short

test : all
	GDB=$(GDB) python3 run_tests.py

clean :
	rm -f minichlink-sim blink.elf blink.bin

.PHONY : all test clean
