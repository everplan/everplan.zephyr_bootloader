/*******************************************************************************
 * Application Processor Entry Point - Real Mode to Protected Mode
 * 
 * This code is executed by Application Processors after receiving SIPI.
 * It must be located at 0x9000 (vector 0x09) for APs to jump to.
 * 
 * Based on ASA RAS AP startup sequence with INIT-SIPI-SIPI protocol.
 ******************************************************************************/

.code16                          # Start in real mode (APs start in real mode)
.org 0x0000                      # This will be loaded at 0x9000

/*******************************************************************************
 * AP Entry Point - Called after SIPI from BSP
 ******************************************************************************/
.globl ap_entry_start
ap_entry_start:
    cli                          # Disable interrupts
    cld                          # Clear direction flag
    
    # Clear segment registers
    xor     %ax, %ax
    mov     %ax, %ds
    mov     %ax, %es
    mov     %ax, %fs
    mov     %ax, %gs
    mov     %ax, %ss
    
    # Set up temporary stack for AP (each AP gets own stack)
    # BSP will have set up individual stacks at different addresses
    mov     $0x8000, %sp         # Temporary stack (will be adjusted per AP)
    
    # Enable A20 line (same as BSP)
    call    ap_enable_a20
    
    # Load GDT (shared with BSP)
    lgdt    gdt_pointer
    
    # Switch to protected mode
    mov     %cr0, %eax
    or      $1, %eax             # Set PE bit
    mov     %eax, %cr0
    
    # Far jump to protected mode code
    ljmp    $0x08, $ap_protected_mode

/*******************************************************************************
 * AP Protected Mode Entry
 ******************************************************************************/
.code32                          # Now in protected mode
ap_protected_mode:
    # Set up data segments
    mov     $0x10, %ax           # Data segment selector
    mov     %ax, %ds
    mov     %ax, %es
    mov     %ax, %fs
    mov     %ax, %gs
    mov     %ax, %ss
    
    # Set up per-AP stack
    # Each AP gets unique stack: 0x8000 - (AP_ID * 0x1000)
    # This is a simplified approach - real implementation would
    # coordinate with BSP for proper stack allocation
    mov     $0x8000, %esp        # Base stack address
    
    # Get APIC ID to determine our AP number
    mov     $0xFEE00020, %eax    # APIC ID register address
    mov     (%eax), %ebx
    shr     $24, %ebx            # Extract APIC ID from bits 31:24
    
    # Calculate per-AP stack: ESP = 0x8000 - (APIC_ID * 0x1000)
    mov     %ebx, %eax
    shl     $12, %eax            # Multiply APIC_ID by 4KB (0x1000)
    mov     $0x8000, %esp
    sub     %eax, %esp
    
    # AP is now ready - call C function for AP initialization
    call    ap_main_entry
    
    # If AP function returns, halt this processor
ap_halt:
    hlt
    jmp     ap_halt

/*******************************************************************************
 * AP A20 Line Enable (same as BSP method)
 ******************************************************************************/
.code16
ap_enable_a20:
    # Method 1: Fast A20 via port 0x92
    in      $0x92, %al
    or      $2, %al
    out     %al, $0x92
    
    # Method 2: Keyboard controller (backup)
ap_a20_wait1:
    in      $0x64, %al
    test    $2, %al
    jnz     ap_a20_wait1
    
    mov     $0xD1, %al
    out     %al, $0x64
    
ap_a20_wait2:
    in      $0x64, %al
    test    $2, %al
    jnz     ap_a20_wait2
    
    mov     $0xDF, %al
    out     %al, $0x60
    
    ret

/*******************************************************************************
 * Shared GDT Pointer (same as BSP)
 * Note: In real implementation, BSP would set up this data
 ******************************************************************************/
.align 4
gdt_pointer:
    .word   gdt_end - gdt_start - 1    # GDT limit
    .long   gdt_start                   # GDT base address

/*******************************************************************************
 * Shared GDT Table (same as BSP uses)
 ******************************************************************************/
.align 8
gdt_start:
    # NULL descriptor (entry 0)
    .quad   0x0000000000000000
    
    # 32-bit Code segment (entry 1) - selector 0x08
    .word   0xFFFF              # Limit 0:15
    .word   0x0000              # Base 0:15  
    .byte   0x00                # Base 16:23
    .byte   0x9A                # Access: Present, Ring 0, Code, Readable
    .byte   0xCF                # Granularity: 4KB, 32-bit, Limit 16:19
    .byte   0x00                # Base 24:31
    
    # 32-bit Data segment (entry 2) - selector 0x10
    .word   0xFFFF              # Limit 0:15
    .word   0x0000              # Base 0:15
    .byte   0x00                # Base 16:23  
    .byte   0x92                # Access: Present, Ring 0, Data, Writable
    .byte   0xCF                # Granularity: 4KB, 32-bit, Limit 16:19
    .byte   0x00                # Base 24:31
    
gdt_end:

/*******************************************************************************
 * AP Synchronization and Communication Area
 ******************************************************************************/
.align 4
ap_sync_data:
ap_count:           .byte   0       # Number of APs that have started
ap_ready_flag:      .byte   0       # Flag indicating AP is ready
ap_bsp_command:     .long   0       # Command from BSP to APs
ap_response_addr:   .long   0       # Address for AP responses

/*******************************************************************************
 * Padding and Signature
 ******************************************************************************/
.org 0x3F0                           # Near end of 1KB block
ap_signature:
    .ascii  "APENTRY"                # AP entry signature
    .byte   0x01                     # Version