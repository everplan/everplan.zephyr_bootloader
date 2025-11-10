/*******************************************************************************
 * Application Processor Entry Point Linker Script
 * 
 * This creates a binary that can be loaded at 0x9000 for AP startup
 * after receiving SIPI from BSP
 ******************************************************************************/

ENTRY(ap_entry_start)

SECTIONS
{
    /* Load at 0x9000 (SIPI vector 0x09) */
    . = 0x0000;
    
    /* AP entry point code (real mode) */
    .ap_entry : {
        *(.text)
        *(.text.*)
    }
    
    /* AP data */
    .ap_data : {
        *(.data)
        *(.data.*)
        *(.rodata)
        *(.rodata.*)
    }
    
    /* AP BSS */
    .ap_bss : {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }
    
    /* Discard unwanted sections */
    /DISCARD/ : {
        *(.note*)
        *(.comment)
        *(.eh_frame*)
        *(.debug*)
    }
}

/* Ensure we don't exceed 1KB for AP entry */
ASSERT(. <= 0x400, "AP entry point exceeds 1KB limit")