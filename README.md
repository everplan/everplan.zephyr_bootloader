# Zephyr OS Bootloader

A custom bootloader based on ASA RAS architecture that loads at 0x9000, switches from real mode to protected mode, and transfers control to Zephyr OS at 2GB (0x80000000).

## Overview

This bootloader is designed to:
- Load at memory address 0x9000 (36KB)
- Initialize basic hardware (A20 line, GDT)
- Switch from 16-bit real mode to 32-bit protected mode
- Transfer control to Zephyr OS entry point at 2GB
- Currently includes a Zephyr OS simulation for testing

## Architecture

### Memory Layout

```
0x0000 - 0x03FF: Interrupt Vector Table (1KB)
0x0400 - 0x04FF: BIOS Data Area (256 bytes)
0x0500 - 0x6FFF: Free conventional memory
0x7000 - 0x8FFF: Stack area (grows down from 0x9000)
0x9000 - 0x93FF: Bootloader code (1KB)
0x9400 - 0x94FF: GDT and data structures
0x9500 - 0x9FFF: Free space for expansion
...
0x80000000:      Zephyr OS entry point (2GB)
```

### Boot Sequence

1. **Real Mode Entry** (`boot_entry.s`)
   - CPU starts in 16-bit real mode at 0x9000
   - Initialize segment registers and stack
   - Optionally set VGA text mode
   - Call C main function

2. **Hardware Initialization** (`zephyr_boot.c`)
   - Setup Global Descriptor Table (GDT)
   - Enable A20 address line for >1MB memory access
   - Prepare for protected mode switch

3. **Protected Mode Switch**
   - Load GDT
   - Set CR0.PE bit to enable protected mode
   - Far jump to flush CPU pipeline
   - Setup 32-bit segment registers

4. **Zephyr Transfer**
   - Validate Zephyr kernel magic number
   - Jump to Zephyr OS entry point at 0x80000000
   - Transfer control to operating system

## Files

- **`zephyr_boot.c`** - Main C bootloader implementation
- **`boot_entry.s`** - Assembly entry point and low-level routines
- **`zephyr_bootloader.h`** - Header with data structures and constants
- **`Makefile`** - Build system with testing and debugging support
- **`README.md`** - This documentation

## Building

### Prerequisites

- GCC cross-compiler for i386 (`gcc-multilib` on Ubuntu)
- GNU Binutils (`binutils`)
- QEMU for testing (`qemu-system-i386`)
- Make

### Build Commands

```bash
# Build the bootloader
make

# Test in QEMU
make test

# Generate disassembly
make disasm

# Show memory map
make memory-map

# Clean build files
make clean

# Show help
make help
```

### Build Output

- **`bin/zephyr_bootloader.bin`** - Raw binary image
- **`build/zephyr_bootloader.elf`** - ELF executable with debug symbols
- **`build/zephyr_bootloader.map`** - Linker memory map
- **`build/zephyr_bootloader.dis`** - Disassembly listing

## Testing

### QEMU Simulation

```bash
make test
```

This will:
1. Create a floppy disk image with the bootloader
2. Launch QEMU to boot the disk image
3. Show bootloader output and Zephyr simulation

### Expected Output

```
Zephyr Bootloader Starting...
Switching to Protected Mode...
*** Zephyr OS Starting ***
Zephyr Kernel Initialization Complete
Scheduler Running with 2 threads
```

### Debugging

```bash
# Start QEMU with GDB server
make debug-server

# In another terminal, connect GDB
make debug

# Set breakpoint at entry point
(gdb) b *0x9000
(gdb) c
```

## Technical Details

### GDT Configuration

The bootloader sets up a minimal GDT with:
- **Entry 0**: NULL descriptor (required)
- **Entry 1**: 32-bit code segment (selector 0x08)
- **Entry 2**: 32-bit data segment (selector 0x10)
- **Entry 3**: 16-bit code segment (selector 0x18)

### A20 Line Enabling

Two methods are implemented:
1. **Fast method**: Port 0x92 bit manipulation
2. **Keyboard controller**: Traditional PS/2 method

### Zephyr Integration

The bootloader prepares for Zephyr OS by:
- Setting up flat memory model (4GB segments)
- Enabling 32-bit protected mode
- Preparing boot information structure
- Jumping to kernel entry point

## Customization

### Changing Load Address

To change the load address from 0x9000:

1. Update `BOOTLOADER_LOAD_ADDR` in `zephyr_bootloader.h`
2. Modify the linker script load address in `Makefile`
3. Update assembly constants in `boot_entry.s`

### Real Zephyr Integration

To boot a real Zephyr kernel:

1. Disable simulation mode:
   ```c
   #define ZEPHYR_SIMULATION_ONLY 0
   ```

2. Implement kernel loading:
   ```c
   void load_zephyr_kernel(void) {
       // Load kernel image from disk/network to 0x80000000
       // Setup memory map
       // Prepare boot parameters
   }
   ```

3. Build Zephyr with correct entry point:
   ```
   CONFIG_KERNEL_ENTRY=0x80000000
   ```

### Adding Disk Support

To load Zephyr from disk:

1. Add BIOS INT 13h disk reading functions
2. Implement file system support (FAT12/16/32)
3. Load kernel image to memory
4. Parse ELF/binary format

## Memory Requirements

- **Bootloader**: ~1KB code + 256 bytes data structures
- **Stack**: 4KB (0x8000-0x9000)
- **Zephyr Kernel**: Up to 16MB at 2GB boundary
- **Total RAM**: Minimum 256MB recommended

## Limitations

- Currently x86-32 only (no x86-64 support)
- No long mode transition
- Simple flat memory model
- No ACPI parsing
- No multiboot support (custom boot protocol)

## Related Projects

- **ASA RAS**: Intel ASA (Architectural Simulation and Analysis) framework
- **Zephyr RTOS**: Real-time operating system
- **GRUB**: GNU Grand Unified Bootloader
- **SYSLINUX**: Lightweight bootloader suite

## License

Based on Intel ASA RAS codebase. See individual file headers for specific licensing terms.

## Contributing

1. Fork the repository
2. Create a feature branch
3. Make changes with appropriate tests
4. Submit a pull request

## Support

For questions or issues:
- Check QEMU output for boot messages
- Use `make disasm` to examine generated code
- Enable debug mode for verbose output
- Test in QEMU before real hardware