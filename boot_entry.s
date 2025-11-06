/*******************************************************************************
 * Zephyr Bootloader Assembly Entry Point
 * 
 * This file contains the real mode entry point and low-level assembly routines
 * for switching to protected mode and jumping to Zephyr OS.
 *
 * Based on ASA RAS boot.s architecture
 ******************************************************************************/

.code16                    # Start in 16-bit real mode
.section .boot.text        # Boot section

# Export symbols for C code
.global _start
.global boot_entry_16
.global protected_mode_entry
.global zephyr_jump_point

# Import C function
.extern bootloader_main

/*******************************************************************************
 * Real Mode Entry Point (loaded at 0x9000)
 ******************************************************************************/
_start:
boot_entry_16:
    # Clear interrupt flag
    cli
    
    # Initialize segment registers to 0x9000 base
    mov $0x900, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    
    # Set up stack at 0x9000 (grows downward)
    mov $0x9000, %sp
    
    # Clear direction flag
    cld
    
    # Enable interrupts briefly for BIOS calls if needed
    sti
    
    # Check if we need to set video mode
    mov video_mode_flag, %eax
    cmp $0, %eax
    je skip_video_setup
    
    # Set VGA text mode 03h (80x25)
    mov $0x03, %ah
    mov $0x03, %al
    int $0x10
    
skip_video_setup:
    # Disable interrupts for mode switch
    cli
    
    # Call C bootloader main function
    call bootloader_main
    
    # Should never reach here
    jmp halt_loop

/*******************************************************************************
 * Protected Mode Entry Point
 ******************************************************************************/
.code32                    # Switch to 32-bit protected mode
protected_mode_entry:
    # Set up 32-bit segment registers
    mov $0x10, %ax         # Data segment selector
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    
    # Set up 32-bit stack
    mov $0x80000, %esp     # Stack at 512KB
    
    # Jump to Zephyr entry point simulation
    jmp zephyr_jump_point

/*******************************************************************************
 * Zephyr Jump Point - Transfer control to Zephyr OS
 ******************************************************************************/
zephyr_jump_point:
    # In a real implementation, this would:
    # 1. Setup memory map for Zephyr
    # 2. Load kernel image to 0x80000000
    # 3. Setup initial page tables
    # 4. Jump to Zephyr entry point
    
    # For simulation, jump to our C simulation function
    call simulate_zephyr_entry
    
    # Fall through to halt if returned
    jmp halt_loop

/*******************************************************************************
 * Utility Functions
 ******************************************************************************/

# A20 Enable via keyboard controller
enable_a20_kbd:
    # Wait for keyboard controller
    call wait_kbd_ready
    
    # Send command to read output port
    mov $0xD1, %al
    out %al, $0x64
    
    call wait_kbd_ready
    
    # Enable A20
    mov $0xDF, %al
    out %al, $0x60
    
    call wait_kbd_ready
    ret

wait_kbd_ready:
    in $0x64, %al
    test $0x02, %al
    jnz wait_kbd_ready
    ret

# A20 Enable via fast method
enable_a20_fast:
    in $0x92, %al
    test $0x02, %al
    jnz a20_done
    or $0x02, %al
    and $0xFE, %al
    out %al, $0x92
a20_done:
    ret

# Memory copy routine (for kernel loading)
copy_memory:
    # ESI = source, EDI = destination, ECX = count
    cld
    rep movsb
    ret

# Check if A20 is enabled
check_a20:
    pushf
    push %ds
    push %es
    
    cli
    
    xor %ax, %ax
    mov %ax, %es
    
    not %ax
    mov %ax, %ds
    
    mov $0x0500, %di
    mov $0x0510, %si
    
    mov %es:(%di), %al
    push %ax
    
    mov %ds:(%si), %al
    push %ax
    
    movb $0x00, %es:(%di)
    movb $0xFF, %ds:(%si)
    
    cmpb $0xFF, %es:(%di)
    
    pop %ax
    mov %al, %ds:(%si)
    
    pop %ax
    mov %al, %es:(%di)
    
    mov $0, %ax
    je check_a20_exit
    mov $1, %ax
    
check_a20_exit:
    pop %es
    pop %ds
    popf
    ret

/*******************************************************************************
 * Error Handling
 ******************************************************************************/
halt_loop:
    hlt
    jmp halt_loop

# Print error message (16-bit mode)
print_error:
    mov $error_msg, %si
    call print_string_16
    jmp halt_loop

print_string_16:
    lodsb
    or %al, %al
    jz print_done
    mov $0x0E, %ah
    mov $0x07, %bx
    int $0x10
    jmp print_string_16
print_done:
    ret

/*******************************************************************************
 * Data Section
 ******************************************************************************/
.section .boot.data

# Boot configuration
video_mode_flag:    .long 1        # 1 = set video mode, 0 = skip

# Boot messages
boot_msg:           .asciz "Zephyr Bootloader Starting...\r\n"
mode_switch_msg:    .asciz "Switching to Protected Mode...\r\n"
zephyr_start_msg:   .asciz "Starting Zephyr OS...\r\n"
error_msg:          .asciz "Boot Error!\r\n"

# Memory layout constants (for reference)
.equ BOOTLOADER_BASE,   0x9000
.equ GDT_BASE,         0x9400
.equ STACK_BASE,       0x8000
.equ ZEPHYR_ENTRY,     0x80000000

# GDT for protected mode (will be setup by C code)
.align 16
gdt_base:
    .fill 32, 1, 0      # Space for GDT entries

# Boot sector signature (if building as boot sector)
.section .boot.signature
.org 510
.word 0xAA55