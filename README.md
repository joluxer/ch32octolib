# ch32fun

An open source development environment (tooling, headers, examples) for the [CH32V003](http://www.wch-ic.com/products/CH32V003.html) (and many other riscv chips made by WCH) with gcc-riscv64 that can be used in Windows (Native), Linux and/or WSL.  The CH32V003 is 10-cent part with a RISC-V EC core that runs at 48MHz, has 16kB of flash and 2kB of RAM and a bunch of peripherals.  It also comes in SOP-8, QFN-20 and SOIC packages.  You can get the datasheet [here](http://www.wch-ic.com/downloads/CH32V003DS0_PDF.html).

The goal of this project is to develop the tooling and environment for efficient use of the CH32V003.  Avoid complicated HALs, and unleash the hardware! The existing EVT is massive, and dev environment weighty.  This project specifically avoids the HAL and makes it so you can just use the [TRM](http://www.wch-ic.com/downloads/CH32V003RM_PDF.html). In contrast, blinky is only 500 bytes with ch32fun, boots faster, and significantly simpler overall.

ch32fun contains:
1. Examples using ch32fun, but not as many as using the HAL.  Most of which are centered around the ch32v003, but even many of those are compatible with other processors.
2. "minichlink" which uses the WCH CH-Link with libusb, for cross-platform use.
  * An STM32F042 Programmer, the [NHC-Link042](https://github.com/NgoHungCuong/NHC-Link042)
  * A series of programmers with common API under common name [*funprog*](minichlink/funprog):
    * [ESP32-S2](https://github.com/cnlohr/esp32s2-cookbook/tree/master/ch32v003programmer)
    * [CH32V003](https://github.com/cnlohr/rv003usb/tree/master/rvswdio_programmer)
    * [CH570](https://github.com/cnlohr/ch570funprog/)
    * [ATMEGA](https://github.com/monte-monte/funprog_atmega/)
    * [ESP32](https://github.com/monte-monte/funprog_esp32/)
  * The official WCH Link-E Programmer.
  * An Arduino-based interface, [Ardulink](https://gitlab.com/BlueSyncLine/arduino-ch32v003-swio).
  * Support for built-in USB ISP bootloader that is present on all WCH chips with USB peripheral
  * Supports gdbserver-style-debugging for use with Visual Studio.
  * Supports printf-over-single-wire. (At about 400kBaud)
3. An extra copy of libgcc so you can use unusual risc-v build chains, located in the `misc/libgcc.a`.
4. A folder named "ch32fun" containing a single self-contained source file and header file for compling apps for the ch32v003.
5. On some systems ability to "printf" back through
6. A demo bootloader.

## Other family support

Currently, there is support for the ch32x035, ch32v002, ch32v004, ch32v005, ch32v006, ch32v007, ch32v103, ch32v203, ch32v208, ch32v303, ch32v305 and ch32v307. Recently support for ch570, ch572, ch571, ch573, ch581, ch582, ch583, ch584, ch585 and ch591, ch592 was added. Some obscure chips like ch32m030, ch641, ch643, ch645 should also work, test reports on those will be appreciated.

GDB is mostly tested on the 003, but works, to a limited degree on the other processors.

## Breaking Changes

These changes affect projects that were written for upstream ch32fun.

### CH32: the flash is linked at 0x08000000

This applies to all CH32 chips and to CH64x. CH5xx chips are not affected, the address of their flash is 0x0.

* Addresses in the ELF, map, listing and Intel HEX files start at 0x08000000 instead of 0x0. The generated .bin is flashed as before.
* Reset still starts in the alias of the flash at 0x0. The reset vector jumps to `reset_trampoline`, which jumps to the link address of `handle_reset`.
* If you provide your own vector table, slot 0 must jump to `reset_trampoline`, not to `handle_reset`. Otherwise the startup code runs in the alias and sets up wrong addresses, there is no error message.
* If you provide your own startup code (`FUNCONF_OVERRIDE_STARTUP`), it can use the vector tables from the chip headers, these jump to `reset_trampoline` and from there to your `handle_reset`. If you do not want the trampoline, provide your own vector table and check the link address in the map file.
* Your own linker scripts (`LINKER_SCRIPT`) keep their link address. The trampoline works with any link address. Place `.text.reset_trampoline` in a part of the flash that is visible at 0x0 after reset.
* The bootloader and run-from-RAM linker scripts in this repository are unchanged.
* The gdbserver in minichlink announces the flash at 0x08000000 and at 0x0, `load` works with both link addresses. You do not need to declare the memory with `mem` commands in gdb or in your IDE. If your settings still contain such commands, remove them: they replace the memory map of the gdbserver with regions that gdb does not treat as flash, and `load` only works with the map of the gdbserver.
* With the OpenOCD from WCH, breakpoints at 0x08000000 are reported not to work on the CH32V003. They work with minichlink.

### minichlink: the gdbserver keeps running after `kill`

`kill` in gdb, or the terminate button of an IDE, resets the chip and lets the program start again. The gdbserver waits for the next session, it no longer ends.

* If your scripts or IDE settings start minichlink for every debug session and rely on `kill` to end it, use `minichlink -g` (or `--gdb-once`) instead of `-G`. It ends when gdb closes the connection.
* CTRL-C and `monitor shutdown` end the gdbserver, too. They remove the breakpoints from the flash before, and let the program run.
* `minichlink -A` and `-e` now connect the WCH-LinkE to the chip. Without a chip, they end with an error.

### Interrupts are enabled when main is entered, not earlier

C++ constructors run with interrupts disabled, on all chips and with every setting of `FUNCONF_ENABLE_HPE`.

### The linker reserves RAM for the stack

The linker script reserves `_stack_size` bytes at the end of the RAM. If data and stack do not fit together, the linker reports that the region `RAM` overflowed.

The default is 1/8 of the RAM, at least 128 and at most 2048 bytes: 256 bytes on the CH32V003, 2048 bytes on chips with 16K of RAM or more. Think about how much your project needs, and set it in the Makefile of your project:

```
LDFLAGS+=-Wl,--defsym=_stack_size=512
```

* The linker only reserves the space. It does not check how much stack the program uses. The stack can still grow into free RAM below `_stack_bottom`.
* The memory usage that the linker prints shows `RAM` without the stack, and `STACK` always at 100%.
* CH32H41x: `_stack_size` is the stack of the V3F core. The stack of the V5F core in the DTCM is not reserved.
* Your own linker scripts, and the bootloader and run-from-RAM linker scripts in this repository, do not reserve a stack.

### `FUNCONF_ISR_IN_RAM` has its own section

The option now also works on CH32 chips. The vector table is in the section `.ram_vector_table` at the start of the RAM.

* If you use the option with your own linker script (`LINKER_SCRIPT`), copy the section `.ram_vector_table` and its symbols from `ch32fun/ch32fun.ld`. Without them, the linker reports undefined symbols.
* Only the table and the default handlers are in RAM. Your handlers stay in flash, unless you put them into RAM yourself, for example with `__attribute__((section(".data.vector_handler")))`.
* CH32V103, CH571 and CH573: the vector table holds jump instructions. These do not reach from RAM to flash, your handlers must be in RAM too.

### `FUNCONF_CUSTOM_MTVEC` is removed

To set `mtvec` in your application, use `FUNCONF_TINYVECTOR`. The startup code does not write `mtvec` then. See `examples/vector_free_table_irq`.

## Getting Started

For installation / setup instructions, see the [wiki page here](https://github.com/cnlohr/ch32fun/wiki/Installation)

If you have some CH32 chips (CH32V003 if I had to guess, or maybe even CH570), and don't have an official programmer (WCH Link-E), but want to start programming right here right now, you may be in luck. Because if you have Arduino Nano, UNO or Pro Micro, or any of ESP32 (including S2, S3, C3, C6) - you have all you need for this! Go to [funprog_atmega](https://github.com/monte-monte/funprog_atmega/) or [funprog_esp32](https://github.com/monte-monte/funprog_esp32/) and follow instructions there to get yourself a full-featured programmer for these wonderful RiscV chips!

## Features!

###  A fast "printf" debug over the programming interface.

And by fast I mean very fast. Typically around 36kBytes/sec.

```
./minichlink -T | pv > /dev/null
Found ESP32S2 Programmer
 536KiB 0:00:15 [36.7KiB/s] [        <=>                     ]
```

You can just try out the debugprintf project, or call SetupDebugPrintf(); and printf() away.

### Debugging support!

Via gdbserver built into minichlink!  It works with `gdb-multiarch` as well as in Visual Studio Code 

With `gdb-multiarch`, run `set osabi none` before connecting (`make gdbclient` and the examples do): it otherwise treats the ELF as a Linux program and single-steps by setting breakpoints, which on these chips means rewriting a flash page for every step.

`load` writes the program to the flash, but does not reset the chip. Reset it before:

```
monitor reset halt
maintenance flush register-cache
load
```

#### Start the gdbserver

| Command | Program on the chip |
|---|---|
| `minichlink -e -G` | keeps running until gdb connects, no reset |
| `minichlink -A -G` | is halted where it is, no reset |
| `minichlink -aG` | is reset and halted at its start |

`-e` and `-A` must be the first command. Without them, minichlink resets the chip when it starts.

#### Connect gdb to the program

What to enter depends only on the state of your gdb. It makes no difference whether the gdbserver has just been started or has already served other sessions.

| State of gdb | Command |
|---|---|
| just started, or after `disconnect` | `target extended-remote :3333` |
| after `detach` or `kill` | `attach 1` |

`target extended-remote` connects to the gdbserver and attaches to the program in one step. The program is halted where it is, without a reset. A script that starts a new gdb for every session only needs this command.

`detach` and `kill` leave gdb connected to the gdbserver, but without a program. `attach 1` gets it back. After `disconnect` there is no connection, `attach 1` does not reach the gdbserver then.

Do not use `target extended-remote` or `attach 1` while gdb is still attached. gdb offers to kill the program, which resets the chip, and in batch mode it does not wait for an answer. Use `detach` before.

This command for your gdb script attaches only if it is necessary:

```
define dock
  if $_thread == 0
    attach 1
  end
end

target extended-remote :3333
dock
```

With `target remote` instead of `target extended-remote`, `detach` and `kill` also close the connection. Connect again with `target remote :3333`, `attach 1` is not available.

#### End a debug session

| In gdb | Program on the chip | gdbserver | gdb (`extended-remote`) |
|---|---|---|---|
| `detach` | continues | waits for the next session | stays connected |
| `kill` | starts again after a reset | waits for the next session | stays connected |
| `disconnect` | continues | waits for the next session | is not connected |
| `quit`, gdb crashes | continues | waits for the next session | ends |
| `monitor shutdown` | continues | ends | loses the connection |

CTRL-C in the terminal of minichlink ends the gdbserver like `monitor shutdown`. The breakpoints are removed from the flash in all cases.

`detach` only releases the program, the connection of `target extended-remote` to the gdbserver remains. `monitor` commands still work and act directly on the chip: `monitor halt` halts the program, like `minichlink -A`. It stays halted when gdb ends, until `monitor resume` or the next session.

`minichlink -G` (or `--gdb-keep`) stays ready for further sessions. `minichlink -g` (or `--gdb-once`) ends when gdb closes the connection, this is useful in scripts. Its exit code is 0 after a session, and not 0 if the gdbserver could not start.

The boot area and the option bytes are read-only for gdb. Use `minichlink -w` to write them.

CH32H41x: do not use `load` and breakpoints in the flash yet. minichlink can only erase the whole flash of this chip, so both destroy the program. `minichlink -w` works for a single image. Erasing by page is an open task, help and test reports from owners of this chip are welcome.

### RAM that survives a reset

Variables in the section `.noinit` are neither cleared nor initialized by the startup code. They keep their value over a reset, for example to pass data between a bootloader and an application. After power-on, their content is undefined.

```
struct Handover { uint32_t magic; uint32_t command; };
__attribute__((section(".noinit"))) volatile struct Handover handover;
```

Set the size in the Makefile of your project, it is rounded up to 16 bytes. Without it, the linker reports that the region `NOINIT` overflowed.

```
LDFLAGS+=-Wl,--defsym=_noinit_size=16
```

The area is at the end of the RAM, the stack starts below it. The address depends only on the RAM size of the chip and on `_noinit_size`. Programs that share the area need the same `_noinit_size`. Put everything into one struct, the linker does not guarantee the order of single variables.

## Building and Flashing

```
cd examples/blink
make
```

text = code, data = constants and initialization values, bss = uninitialized values.  
dec is the sum of the 3 and reflects the number of bytes in flash that will get taken up by the program.

The generated .bin is used by minichlink and the .hex file is compatible with the official WCH flash tool.  

## VSCode +/- PlatformIO

Note: PlatformIO is generally used for CI on this repo. While PlatformIO can be used to code and debug a ch32fun project inside VSCode, you can also do it completely without PlatformIO: For that, see [template project](https://github.com/cnlohr/ch32fun/tree/master/examples/template/.vscode).

This project can be built, uploaded and debugged with VSCode and the PlatformIO extension. Simply clone and open this project in VSCode and have the PlatformIO extension installed. Use the [project environment switcher](https://docs.platformio.org/en/latest/integration/ide/vscode.html#project-tasks) to select a specific example, such as "blink".

To create a new PlatformIO firmware project based on ch32fun, simply use the [PlatformIO Home](https://docs.platformio.org/en/latest/home/index.html)'s "New Project" wizard and set "Framework" to "ch32v003fun". There are [various examples](https://github.com/Community-PIO-CH32V/platform-ch32v/tree/develop/examples/blinky-ch32v003fun).

![pio_proj](.github/pio_project_creation.png)

The equivalent [PlatformIO Core CLI](https://docs.platformio.org/en/latest/integration/ide/vscode.html#platformio-core-cli) command would be
```sh
pio init -b genericCH32V003F4P6 -O "framework = ch32v003fun"
```

If you want to add your code directly to ch32fun project, please expand the available environments in the `platformio.ini` as [per instructions](https://github.com/cnlohr/ch32fun/blob/49640fbccf231191aa83c6a2bbe9d385535b2d1e/platformio.ini#L48-L53).

Please also note that when you open this project inside PlatformIO, you can use the [project environment switcher](https://docs.platformio.org/en/latest/integration/ide/vscode.html#project-tasks) at the bottom of the VSCode taskbar to select a specific example folder. Otherwise, "Build" will by default build **all** examples.

See [platform-ch32v](https://github.com/Community-PIO-CH32V/platform-ch32v) for further details and installation of the platform.

## clangd

If the C/C++ language server clangd is unable to find `ch32fun.h`, the example will have to be wiped `make clean` and built once with `bear -- make build`, which will generate a `compile_commands.json`, which clangd uses to find the include paths specified in the makefiles.  
`make clangd` does this in one step.
`build_all_clangd.sh` does in `build scripts` does this for all examples.

## Malloc/free unimplemented in ch32fun

Because ch32fun services a wide variety of chips, it's hard to make decisions about what implementation of malloc/free should be used, comparing chips like the ch32v003 with 2kB of RAM, to the CH585 with 128kB of RAM, the decisions about what implementation to use will vary wildly. We've decided it's best for us not to decide for you.  You can choose to use none at all and just allocate statically, or use lists of fixed sizes, or use a heavier free/malloc.  Some malloc implementations you may want to consider are [tinyalloc](https://github.com/thi-ng/tinyalloc), [libmemory](https://github.com/embeddedartistry/libmemory), or other extremely lightweight but less common libraries like [mameMalloc](https://github.com/ar90n/mameMalloc).

## Quick Reference
 * **REQUIRED** for programming/debugging: `SWIO` is on `PD1`. Do not re-use PD1 for multiple functions.
 * **OPTIONAL** `NRST` is on `PD7`. Not needed, defaults as GPIO in some configurations.
 * **OPTIONAL** UART `TX` is on: `PD5`. We recommend using SWIO for `printf` debugging.

![ch32v003a4m6](https://raw.githubusercontent.com/Tengo10/pinout-overview/main/pinouts/CH32v003/ch32v003a4m6.svg)
![ch32v003f4p6](https://raw.githubusercontent.com/Tengo10/pinout-overview/main/pinouts/CH32v003/ch32v003f4p6.svg)
![ch32v003f4u6](https://raw.githubusercontent.com/Tengo10/pinout-overview/main/pinouts/CH32v003/ch32v003f4u6.svg)
![ch32v003j4m6](https://raw.githubusercontent.com/Tengo10/pinout-overview/main/pinouts/CH32v003/ch32v003j4m6.svg)

## More examples / projects?

Other third party tools are adding lots of examples, etc.  See the following repos, for extra libraries, etc.
 * [ch32v003fun_wildwest](https://github.com/recallmenot/ch32v003fun_wildwest)
 * [ch32v003fun_libs](https://github.com/hexeguitar/ch32v003fun_libs)
 * [CH32V003_lib_uart](https://github.com/ADBeta/CH32V003_lib_uart)
 * [CH32Vxxx_lib_i2c](https://github.com/ADBeta/CH32Vxxx_lib_i2c)
 * [CH32Vxxx_lib_swi2c](https://github.com/ADBeta/CH32Vxxx_lib_swi2c)
 * [ch32v003fun_shenanigans](https://github.com/DeadBugEngineering/ch32v003fun_shenanigans)
 * [ch32fun-bmp280-driver](https://github.com/pabloestrado/ch32fun-bmp280-driver)
 * [ch32fun-aht20-driver](https://github.com/pabloestrado/ch32fun-aht20-driver)

## Support

You can open a github ticket or join my Discord in the #ch32fun channel.  Right now invites are private, so just ping me @cnlohr for an invite link.  My PMs are open.

## Contributing to ch32fun
* The ch32fun project has an existing style of coding both in formatting and in overall design philosophy. Please ensure your code meets these standards.  Continuing development of this aesthetic takes place primarily on our Discord community which contributors are encouraged to join.  Please reach out to @cnlohr on Discord.

* Contributors who propose significant contributions to ch32fun are encouraged to join our Discord to discuss your plans at the early stages of your design.  The community can provide guidance and other assistance to facilitate your work with both technical and stylistic guidance.  Specifically, contributions from outside of our community will receive greater scrutiny.

* While English is the primary language of this project, contributions are best made in the native language of the contributor unless they feel comfortable with doing so in English.  Our project has members from all over the world, please don’t let your comfort with English stop you from contributing.

* Contributions must be the work of the submitter.  If other resources are used in the development of the work, they must be primarily the work of the submitter.  Tool generated code from documents will not be accepted.  To this end, contributors must be able to discuss in detail the technical aspects of their work as well as the motivations for creating it.

* Once a contribution is accepted, its submitter is expected to provide basic support for their code.  If you are tagged in an issue, please accept ownership of the issue and work to resolve it.

### Footnotes/links

 * https://raw.githubusercontent.com/openwch/ch32v003/main/RISC-V%20QingKeV2%20Microprocessor%20Debug%20Manual.pdf Debugging Manual
 * http://www.wch-ic.com/downloads/QingKeV2_Processor_Manual_PDF.html Processor Manual
 * http://www.wch-ic.com/downloads/CH32V003RM_PDF.html Technical Reference Manual
 * http://www.wch-ic.com/downloads/CH32V003DS0_PDF.html Datasheet
 * https://github.com/CaiB/CH32V003-Architecture-Exploration/blob/main/InstructionTypes.md Details for the compressed ISA on this chip.
 * The CH32V003 has xv extensions, you can use this customized version of rvcodec.js to work with its opcodes: https://xw.macyler.moe/
