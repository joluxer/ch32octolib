=====================================
Simulator to test minichlink
=====================================

Runs minichlink against a real gdb, without hardware. The simulator replaces libusb and contains a WCH-LinkE, the
debug module, the RV32EC core and the flash controller of a CH32V003. The source files of minichlink are not changed.

State: working draft. It is not part of the CI yet.

Usage
=====

::

    make
    make test
    python3 run_tests.py dock

``make test`` needs ``gdb-multiarch``, ``python3``, the libraries to build minichlink, and a RISC-V toolchain to build
``examples/blink``. Use ``PREFIX=`` and ``GDB=`` for other names of the tools. Port 3333 must be free. The last line runs
only the tests with ``dock`` in their name.

With the toolchain from Debian or Ubuntu and picolibc::

    I=/usr/lib/picolibc/riscv64-unknown-elf/include
    make NEWLIB=$I EXTRA_CFLAGS="-isystem $I"

To try something by hand::

    SIM_PROGRAM=blink.bin SIM_LOG=1 ./minichlink-sim -e -G

``kill -USR1`` prints the state of the chip. The other settings are described at the top of ``sim.c``.

What is simulated
=================

* LinkE: connecting and disconnecting, access to the debug module. Without a connection, all accesses succeed, reads
  return 0. The real LinkE was observed to behave like this.
* Debug module: halt, resume, reset, single step, abstract commands, program buffer, autoexec, ``dcsr.ebreakm``. An
  abstract command on a running CPU sets an error that stays until it is cleared.
* Core: all instructions of ``blink``, exceptions. No interrupts.
* Flash: page and mass erase, page programming, alias at 0x0. The size is 16 KB.

What is not simulated
=====================

* The timing. Time only passes with the accesses to the debug module.
* Option bytes, boot area, and the locks of the flash, except for LOCK and FLOCK.
* Peripherals: registers only store values. The clock is always ready.
* Other chips and other programmers.

A passed test does not replace a test with hardware.

Open points
===========

* Location in the repository and license header.
* Job in the CI, with the packages for gdb and the toolchain.
* Split ``sim.c`` into LinkE, debug module, core and flash. Use the identifiers from the manuals.
* Test the core on its own, for example with riscv-tests.
* Option bytes and boot area, needed to test the options for write permissions.
* Further chips, for example CH5xx, V20x and H41x.
* Free choice of the port, so that tests can run in parallel. minichlink has a fixed port.
* Other programmers, at least funprog.
