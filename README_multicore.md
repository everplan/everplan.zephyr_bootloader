# Zephyr OS Bootloader with Multi-Core Support

A bootloader based on Intel ASA RAS architecture that loads at 0x9000, switches from real mode to protected mode, and jumps to Zephyr OS at 2GB with full multi-core INIT-SIPI-SIPI support.

## Overview

This bootloader implements the complete Intel INIT-SIPI-SIPI sequence for multi-core processor startup, based on the production-quality implementation found in Intel's ASA RAS framework.

## Architecture

### Memory Layout
```
0x0000-0x7000   : Reserved (BIOS, IVT)
0x7000-0x7FFF   : AP Control Structure (BSP-AP communication)
0x8000-0x8FFF   : AP Stacks (4KB per AP, growing down)
0x9000-0x93FF   : Main Bootloader Code (BSP entry point)
0x9000-0x93FF   : AP Entry Point (loaded separately for SIPI)
0x9400-0x97FF   : GDT and data structures
0x9800+         : Zephyr kernel load area
0x80000000      : Zephyr OS entry point (2GB)
```

### Multi-Core Boot Sequence

1. **BSP (Bootstrap Processor) Initialization**:
   - Sets up GDT and enables A20 line
   - Detects available Application Processors
   - Initializes AP control structure at 0x7000
   - Loads AP entry point code at 0x9000

2. **INIT-SIPI-SIPI Protocol** (per Intel specification):
   - **INIT IPI**: Sends INIT interrupt to reset AP to known state
   - **10ms delay**: Mandatory delay after INIT
   - **First SIPI**: Sends Startup IPI with vector 0x09 (0x9000 address)  
   - **200μs delay**: Standard delay between SIPIs
   - **Second SIPI**: Repeat startup vector (ensures AP starts even if first SIPI missed)

3. **AP (Application Processor) Startup**:
   - APs receive SIPI and jump to 0x9000
   - Switch from real mode to protected mode
   - Load same GDT as BSP
   - Initialize local APIC
   - Signal ready to BSP via shared control structure
   - Wait for BSP to signal Zephyr startup

4. **Synchronized Zephyr Launch**:
   - BSP waits for all APs to signal ready
   - BSP loads and validates Zephyr kernel
   - BSP signals APs to start Zephyr
   - All processors jump to Zephyr entry point simultaneously

## Files

### Core Components
- **`zephyr_boot.c`**: Main bootloader (BSP code)
- **`ap_entry.s`**: AP real-mode entry point (assembled separately)
- **`ap_main.c`**: AP protected-mode initialization
- **`boot_entry.s`**: BSP real-mode entry point
- **`zephyr_bootloader.h`**: Common definitions and structures

### Build System
- **`Makefile`**: Builds both BSP and AP components
- **`bootloader.ld`**: Linker script for main bootloader
- **`ap_entry.ld`**: Linker script for AP entry point

## INIT-SIPI-SIPI Implementation Details

Based on Intel ASA RAS production code, implementing the exact sequence:

### IPI Delivery Modes
```c
typedef enum {
    FIXED = 0,
    LOWEST_PRIORITY = 1,
    SMI = 2,
    NMI = 4,
    INIT = 5,          /* INIT IPI for AP reset */
    STARTUP = 6        /* SIPI for AP startup */
} ipi_delivery_mode_t;
```

### INIT IPI Sequence
```c
// Send INIT IPI to target AP
icr_high = (ap_apic_id << 24);
icr_low = (INIT << 8) | LEVEL_ASSERT_MASK | TRIGGER_MODE_LEVEL_MASK;
write_apic_register(APIC_ICR_HIGH, icr_high);
write_apic_register(APIC_ICR_LOW, icr_low);
```

### SIPI Sequence  
```c
// Send SIPI with startup vector
icr_high = (ap_apic_id << 24);
icr_low = STARTUP_VECTOR | (STARTUP << 8) | LEVEL_ASSERT_MASK;
write_apic_register(APIC_ICR_HIGH, icr_high);
write_apic_register(APIC_ICR_LOW, icr_low);
```

### Timing Requirements
- **INIT-to-SIPI delay**: 10ms (per Intel specification)
- **SIPI-to-SIPI delay**: 200μs (standard practice)
- **AP ready timeout**: 5 seconds (implementation-specific)

## Multi-Core Synchronization

### AP Control Structure (0x7000)
```c
struct ap_control {
    volatile uint32_t magic;           /* Sync magic "APSY" */
    volatile uint8_t total_aps;        /* Total APs detected */
    volatile uint8_t ready_aps;        /* APs that signaled ready */
    volatile ap_state_t ap_states[16]; /* Per-AP state tracking */
    volatile uint32_t bsp_command;     /* BSP commands to APs */
    volatile uint32_t zephyr_entry;    /* Zephyr entry point */
    volatile bool start_zephyr;       /* Signal to start Zephyr */
};
```

### AP State Machine
1. **AP_STATE_STARTING**: AP received SIPI, initializing
2. **AP_STATE_READY**: AP completed init, waiting for BSP
3. **AP_STATE_RUNNING**: AP started Zephyr execution
4. **AP_STATE_WAITING**: AP waiting for BSP command  
5. **AP_STATE_ERROR**: AP encountered error

## Building

```bash
make clean
make all
```

This creates:
- **`bin/zephyr_bootloader.bin`**: Main bootloader (loaded by BIOS/bootloader)
- **`bin/ap_entry.bin`**: AP entry point (loaded at 0x9000 for SIPI)

## Testing

```bash
# Test BSP-only boot
make test

# Test with QEMU SMP (simulated multi-core)
qemu-system-i386 -drive format=raw,file=bin/zephyr_bootloader.bin -smp 4

# Debug with GDB
make debug
```

## Integration with Real Zephyr

To integrate with actual Zephyr OS:

1. **Replace simulation code** in `simulate_zephyr_entry()` with real kernel loading
2. **Load Zephyr kernel image** at appropriate memory location  
3. **Pass boot information** structure to Zephyr entry point
4. **Configure AP stacks** for Zephyr's threading system
5. **Set up interrupt vectors** for Zephyr's interrupt handling

### Example Real Integration
```c
void jump_to_zephyr(void) {
    // Load actual Zephyr kernel from storage
    load_zephyr_kernel();
    
    // Prepare boot info for Zephyr
    struct boot_info boot_data = {
        .signature = BOOTLOADER_SIGNATURE,
        .multicore_info_addr = (uint32_t)&mcore_info,
        .memory_map_addr = get_memory_map(),
        // ... other boot parameters
    };
    
    // Signal APs to start Zephyr
    bsp_signal_start_zephyr(ZEPHYR_ENTRY_POINT);
    
    // Jump to real Zephyr entry point
    void (*zephyr_entry)(struct boot_info*) = 
        (void(*)(struct boot_info*))ZEPHYR_ENTRY_POINT;
    zephyr_entry(&boot_data);
}
```

## Debugging Multi-Core Issues

### Common Problems
1. **APs not starting**: Check APIC base address and SIPI vector
2. **Synchronization issues**: Verify memory barriers and cache coherency
3. **Timing problems**: Adjust delays for slower/faster processors
4. **Stack conflicts**: Ensure each AP has unique stack space

### Debug Features
- AP state tracking in control structure
- Timeout handling for AP startup
- Error state detection and reporting
- Memory barrier enforcement for cache coherency

## Compatibility

- **Processors**: Intel x86/x64 with APIC support
- **Platforms**: PC BIOS, UEFI (with compatibility mode)  
- **Memory**: Minimum 4GB for 2GB Zephyr entry point
- **Multi-core**: Supports up to 16 Application Processors

## Based on Intel ASA RAS

This implementation directly adapts the INIT-SIPI-SIPI sequence from Intel's production ASA (Architectural Simulation and Analysis) RAS framework, ensuring compatibility with Intel specifications and real hardware behavior.

The key components adapted from ASA include:

- **IPI delivery mode enumeration** from `asa_dragon_ret.c` and `asa_ipi.c`
- **INIT-SIPI-SIPI timing** with proper 10ms and 200μs delays
- **APIC register programming** for ICR (Interrupt Command Register)
- **Memory barrier usage** for multi-processor synchronization
- **AP state management** for coordinated startup

This ensures the bootloader follows Intel's validated multi-core startup protocols and can reliably start Application Processors on real hardware.