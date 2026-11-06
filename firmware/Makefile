CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Werror -pedantic
LDFLAGS := -lm

SRCS    := tdma_dsp.c alert_sm.c
HDRS    := hal_pins.h tdma_dsp.h alert_sm.h

.PHONY: all test check-main clean

all: test_firmware check-main

test_firmware: test_firmware.c $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_firmware.c $(SRCS) $(LDFLAGS)

check-main: main.c $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) -c main.c -o /tmp/rf_alert_main.o
	rm -f /tmp/rf_alert_main.o

test: all
	./test_firmware

clean:
	rm -f test_firmware /tmp/rf_alert_main.o
