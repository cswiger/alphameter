# Minimal command-line test for libneurosdk2: scan, contact check, EEG with alpha share.
# Uses the same btguard as the app (../../src/btguard.c). Build without it
# (make NOGUARD=1) to reproduce the SDK un-pairing every Bluetooth device.
CXX ?= g++
CC ?= gcc
CXXFLAGS ?= -O2 -Wall -std=c++17
GIO_CFLAGS := $(shell pkg-config --cflags gio-2.0)
GIO_LIBS := $(shell pkg-config --libs gio-2.0)
LDLIBS = -L/usr/local/lib -Wl,-rpath,/usr/local/lib -lneurosdk2 $(GIO_LIBS) -ldl -lpthread

ifdef NOGUARD
GUARD :=
else
GUARD := btguard.o
endif

bbtest: bbtest.cpp $(GUARD)
	$(CXX) $(CXXFLAGS) -I/usr/local/include bbtest.cpp $(GUARD) -o $@ -Wl,--export-dynamic $(LDLIBS)

btguard.o: ../../src/btguard.c
	$(CC) -O2 -Wall -fPIC $(GIO_CFLAGS) -c $< -o $@

clean:
	rm -f bbtest btguard.o
.PHONY: clean
