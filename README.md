# Alpha Meter

![Alpha Meter in demo mode](docs/meter.png)

A biofeedback meter for alpha brainwaves (8–13 Hz) from a BrainBit headband.
One needle rises as alpha strengthens during meditation, and a trend line
shows the last three minutes.

A session has three steps:

1. **Settle the pads.** A head outline shows the four pads (O1, O2, T3, T4)
   turning red, amber, then green as contact improves. Once they all stay
   below 2 MΩ for three seconds it moves on by itself.
2. **Calibrate.** 20 seconds eyes open, then 20 seconds eyes closed, with a
   chime at each change. Eyes-open alpha sets the bottom of the dial and
   strong eyes-closed alpha sets the top, so the meter fits this session.
3. **Meter.** Alpha is measured from O1/O2 as a share of 1–40 Hz power, every
   quarter second over a two-second window, smoothed over a few seconds. When
   any pad shows a burst of movement or jaw tension, the needle holds still
   and a lamp says so.

## Keys

| Key   | Action                                   |
|-------|------------------------------------------|
| Space | Move on: start calibration, or skip it   |
| C     | Calibrate again                          |
| K     | Check the pads again                     |
| R     | Reconnect to the headband                |
| ?     | Show or hide the keys                    |
| Q     | Quit                                     |

## Requirements

BrainBit's `libneurosdk2` isn't packaged for Arch. Install the Ubuntu 24.04
build (1.0.6.39) by hand from the
[linux_neurosdk2](https://github.com/BrainbitLLC/linux_neurosdk2) repository,
plus LLVM's C++ ABI library:

```sh
sudo pacman -S libc++abi
# from an unpacked libneurosdk2.deb (data.tar):
sudo install -Dm755 usr/lib/libneurosdk2.so /usr/local/lib/libneurosdk2.so
sudo install -Dm644 -t /usr/local/include/libneurosdk2 usr/include/libneurosdk2/*.h
sudo ldconfig
```

Close the vendor phone app before starting: the headband talks to one device
at a time. Don't pair it in the Bluetooth settings either; the SDK connects
directly.

## Notes for the SDK developers

Tested with the `ubuntu24_04` package, libneurosdk2 1.0.6.39, on Arch Linux
(glibc 2.44, BlueZ 5.87, Intel `btintel_pcie` adapter) with a BrainBit 2
(family 18, model 2, firmware 1.11.0). `tools/bbtest` is a small
command-line program that reproduces each of these.

1. **Creating a scanner un-pairs every Bluetooth device.**
   `createScanner()` logs `removeAllKnowingDevices` and calls
   `org.bluez.Adapter1.RemoveDevice` for every device BlueZ knows, including
   unrelated paired mice and keyboards, which then need re-pairing. Reproduce
   with `make NOGUARD=1 && ./bbtest` in `tools/bbtest`. This app works around
   it with `src/btguard.c`, which intercepts the three GIO D-Bus call
   functions and refuses `RemoveDevice` for any device that is paired,
   bonded, trusted or connected. Limiting the cleanup to unpaired devices
   that match the scanner's sensor families would fix it.

2. **Heap corruption at process exit.** After a normal session (connect,
   disconnect, `freeSensor`, `freeScanner`), returning from `main` aborts with
   `free(): chunks in smallbin corrupted` inside `spdlog::logger::~logger`,
   called from `spdlog::details::registry::~registry` during `__cxa_finalize`
   of libneurosdk2.so. Reproduce with `BBTEST_NORMAL_EXIT=1 ./bbtest`. The app
   works around it by calling `_exit()` after cleanup.

3. **A dropped link isn't always reported.** Once, about three and a half
   minutes into streaming, the BLE link dropped (`Failed write characteristic
   value: ... Not connected`) but no `SensorStateOutOfRange` reached the
   connection-state callback, and the signal callback simply stopped. The
   app now treats four seconds without data as a lost link.

4. **Packaging.** The library lists `libc++abi.so.1` as needed, but its C++
   symbols bind to libstdc++ (it uses `std::__cxx11` types). The
   `libc++abi.so.1` bundled in `raw_lib/dependencies` (LLVM 7) lacks
   `__cxa_init_primary_exception`, so using the bundled dependencies fails
   to load. A current system `libc++abi` works.

## Build and run

```sh
bin/build && build/alphameter          # with the headband
build/alphameter --demo                # simulated headband
bin/test                               # unit tests, offscreen
bin/install                            # package it into the app launcher
make -C tools/bbtest && tools/bbtest/bbtest 60   # command-line SDK test
```
