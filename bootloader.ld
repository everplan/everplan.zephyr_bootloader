/* Zephyr Bootloader Linker Script */
/* Load address: 0x9000 */

ENTRY(_start)

SECTIONS
{
    . = 0x9000;
    
    .boot : {
        *(.boot.text)
        *(.boot.data)
    }
    
    .text : {
        *(.text)
        *(.text.*)
    }
    
    .rodata : {
        *(.rodata)
        *(.rodata.*)
    }
    
    .data : {
        *(.data)
        *(.data.*)
    }
    
    .bss : {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }
    
    /* Boot signature at end */
    .signature : {
        *(.boot.signature)
    }
    
    /* Discard unwanted sections */
    /DISCARD/ : {
        *(.comment)
        *(.eh_frame)
        *(.note.*)
    }
}