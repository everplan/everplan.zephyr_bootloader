/*******************************************************************************
 * Zephyr Bootloader Header File
 * 
 * Common definitions and interfaces for the Zephyr OS bootloader
 * Based on ASA RAS architecture, loads at 0x9000 and jumps to Zephyr at 2GB
 ******************************************************************************/

#ifndef ZEPHYR_BOOTLOADER_H
#define ZEPHYR_BOOTLOADER_H

#include <stdint.h>
#include <stdbool.h>

/*******************************************************************************
 * Memory Layout Constants
 ******************************************************************************/

/* Bootloader memory layout */
#define BOOTLOADER_LOAD_ADDR     0x9000      /* Where bootloader is loaded */
#define BOOTLOADER_MAX_SIZE      0x400       /* 1KB max bootloader size */
#define GDT_BASE_ADDR           0x9400       /* GDT location */
#define STACK_BASE_ADDR         0x8000       /* Stack base (grows down) */

/* Zephyr OS memory layout */
#define ZEPHYR_ENTRY_POINT      0x80000000   /* 2GB - Zephyr OS entry */
#define ZEPHYR_KERNEL_BASE      0x80000000   /* Kernel base address */
#define ZEPHYR_MAX_KERNEL_SIZE  0x01000000   /* 16MB max kernel size */
#define ZEPHYR_HEAP_START       0x81000000   /* Heap starts after kernel */

/* Multi-core support constants */
#define APIC_BASE_ADDR          0xFEE00000   /* APIC base address */
#define MAX_APPLICATION_PROCESSORS 16        /* Maximum APs supported */
#define AP_STARTUP_VECTOR       0x09         /* AP startup vector (0x9000) */

/* Reserved memory regions */
#define RESERVED_LOW_MEM_MIN    0x0000       /* BIOS/IVT area */
#define RESERVED_LOW_MEM_MAX    0x7000       /* End of reserved low memory */
#define RESERVED_HIGH_MEM_MIN   0xA0000      /* VGA/BIOS ROM area */
#define RESERVED_HIGH_MEM_MAX   0x100000     /* End of reserved high memory */

/*******************************************************************************
 * Magic Numbers and Signatures
 ******************************************************************************/

#define ZEPHYR_MAGIC            0x5A455048   /* "ZEPH" magic number */
#define BOOTLOADER_SIGNATURE    0x544F4F42   /* "BOOT" signature */
#define BOOTLOADER_VERSION      0x00010000   /* Version 1.0.0 */

/*******************************************************************************
 * GDT Segment Descriptors
 ******************************************************************************/

/* GDT entry indices */
#define GDT_NULL_ENTRY          0
#define GDT_CODE32_ENTRY        1
#define GDT_DATA32_ENTRY        2
#define GDT_CODE16_ENTRY        3
#define GDT_TOTAL_ENTRIES       4

/* Segment selectors (index * 8) */
#define NULL_SELECTOR           (GDT_NULL_ENTRY * 8)
#define CODE32_SELECTOR         (GDT_CODE32_ENTRY * 8)
#define DATA32_SELECTOR         (GDT_DATA32_ENTRY * 8)
#define CODE16_SELECTOR         (GDT_CODE16_ENTRY * 8)

/* GDT access byte flags */
#define GDT_ACCESS_PRESENT      0x80
#define GDT_ACCESS_RING0        0x00
#define GDT_ACCESS_RING3        0x60
#define GDT_ACCESS_CODE_DATA    0x10
#define GDT_ACCESS_EXECUTABLE   0x08
#define GDT_ACCESS_READABLE     0x02
#define GDT_ACCESS_WRITABLE     0x02

/* GDT granularity byte flags */
#define GDT_GRAN_4K             0x80
#define GDT_GRAN_32BIT          0x40
#define GDT_GRAN_16BIT          0x00

/*******************************************************************************
 * Data Structures
 ******************************************************************************/

/* GDT Descriptor structure */
struct gdt_descriptor {
    uint16_t limit_low;       /* Limit bits 0-15 */
    uint16_t base_low;        /* Base bits 0-15 */
    uint8_t  base_middle;     /* Base bits 16-23 */
    uint8_t  access;          /* Access byte */
    uint8_t  granularity;     /* Granularity and limit bits 16-19 */
    uint8_t  base_high;       /* Base bits 24-31 */
} __attribute__((packed));

/* GDT Pointer structure */
struct gdt_pointer {
    uint16_t limit;           /* Size of GDT - 1 */
    uint32_t base;            /* Base address of GDT */
} __attribute__((packed));

/* Zephyr kernel information structure */
struct zephyr_kernel_info {
    uint32_t magic;           /* Magic number for validation */
    uint32_t version;         /* Kernel version */
    uint32_t entry_point;     /* Kernel entry point address */
    uint32_t kernel_size;     /* Size of kernel image */
    uint32_t heap_start;      /* Heap start address */
    uint32_t heap_size;       /* Available heap size */
    uint32_t num_cpus;        /* Number of CPUs */
    uint32_t flags;           /* Kernel flags */
    uint32_t reserved[8];     /* Reserved for future use */
} __attribute__((packed));

/* Boot information passed to Zephyr */
struct boot_info {
    uint32_t signature;       /* Boot signature */
    uint32_t version;         /* Bootloader version */
    uint32_t memory_map_addr; /* Address of memory map */
    uint32_t memory_map_size; /* Size of memory map */
    uint32_t kernel_addr;     /* Kernel load address */
    uint32_t kernel_size;     /* Kernel size */
    uint32_t multicore_info_addr; /* Address of multicore info */
    uint32_t reserved[9];     /* Reserved for future use */
} __attribute__((packed));

/* Multi-core processor information */
struct multicore_processor_info {
    uint8_t bsp_apic_id;           /* Bootstrap Processor APIC ID */
    uint8_t total_processors;      /* Total number of processors */
    uint8_t ap_count;              /* Number of Application Processors */
    uint8_t ap_entry_vector;       /* AP startup vector */
    uint8_t ap_apic_ids[MAX_APPLICATION_PROCESSORS]; /* AP APIC IDs */
    bool ap_started[MAX_APPLICATION_PROCESSORS];     /* AP startup status */
    uint32_t ap_stacks[MAX_APPLICATION_PROCESSORS];  /* AP stack addresses */
    uint32_t reserved[4];          /* Reserved for future use */
} __attribute__((packed));

/* IPI (Inter-Processor Interrupt) delivery modes */
enum ipi_delivery_mode {
    IPI_FIXED = 0,
    IPI_LOWEST_PRIORITY = 1,
    IPI_SMI = 2,
    IPI_NMI = 4,
    IPI_INIT = 5,          /* INIT IPI for AP reset */
    IPI_STARTUP = 6        /* SIPI for AP startup */
};

/* APIC register offsets */
#define APIC_ID_REG             0x020   /* APIC ID Register */
#define APIC_VERSION_REG        0x030   /* APIC Version Register */
#define APIC_ICR_LOW_REG        0x300   /* Interrupt Command Register Low */
#define APIC_ICR_HIGH_REG       0x310   /* Interrupt Command Register High */
#define APIC_SPURIOUS_REG       0x0F0   /* Spurious Interrupt Vector Register */
    uint32_t initrd_addr;     /* Initial ramdisk address */
    uint32_t initrd_size;     /* Initial ramdisk size */
    uint32_t cmdline_addr;    /* Command line address */
    uint32_t cmdline_size;    /* Command line size */
    uint32_t reserved[6];     /* Reserved fields */
} __attribute__((packed));

/* Memory map entry */
struct memory_map_entry {
    uint32_t base_addr_low;   /* Base address (low 32 bits) */
    uint32_t base_addr_high;  /* Base address (high 32 bits) */
    uint32_t length_low;      /* Length (low 32 bits) */
    uint32_t length_high;     /* Length (high 32 bits) */
    uint32_t type;            /* Memory type */
    uint32_t attributes;      /* Attributes */
} __attribute__((packed));

/* Memory map types */
#define MEMORY_TYPE_AVAILABLE   1
#define MEMORY_TYPE_RESERVED    2
#define MEMORY_TYPE_ACPI        3
#define MEMORY_TYPE_ACPI_NVS    4
#define MEMORY_TYPE_BAD         5

/*******************************************************************************
 * Function Prototypes
 ******************************************************************************/

/* Main bootloader functions */
void bootloader_main(void);
void setup_gdt(void);
void enable_a20(void);
void switch_to_protected_mode(void);
void jump_to_zephyr(void);

/* Zephyr simulation functions */
void simulate_zephyr_entry(void);
void zephyr_kernel_init(void);
void zephyr_scheduler_start(void);
void zephyr_main_loop(void);

/* Memory management functions */
bool is_memory_available(uint32_t address, uint32_t size);
void setup_memory_map(void);
uint32_t get_total_memory(void);

/* Utility functions */
void print_boot_message(const char* message);
void print_hex(uint32_t value);
void delay_ms(uint32_t milliseconds);
bool check_zephyr_magic(void);

/* Assembly functions (implemented in boot_entry.s) */
extern void _start(void);
extern void boot_entry_16(void);
extern void protected_mode_entry(void);
extern void zephyr_jump_point(void);
extern int check_a20(void);
extern void enable_a20_fast(void);
extern void enable_a20_kbd(void);

/*******************************************************************************
 * Error Codes
 ******************************************************************************/

typedef enum {
    BOOT_SUCCESS = 0,
    BOOT_ERROR_INVALID_MAGIC,
    BOOT_ERROR_MEMORY_MAP,
    BOOT_ERROR_A20_ENABLE,
    BOOT_ERROR_GDT_SETUP,
    BOOT_ERROR_KERNEL_LOAD,
    BOOT_ERROR_PROTECTION_FAULT,
    BOOT_ERROR_UNKNOWN
} boot_error_t;

/*******************************************************************************
 * Configuration Options
 ******************************************************************************/

/* Build-time configuration */
#ifndef BOOTLOADER_DEBUG
#define BOOTLOADER_DEBUG        1     /* Enable debug output */
#endif

#ifndef ENABLE_VIDEO_MODE
#define ENABLE_VIDEO_MODE       1     /* Set VGA text mode on boot */
#endif

#ifndef ZEPHYR_SIMULATION_ONLY
#define ZEPHYR_SIMULATION_ONLY  1     /* Only simulate Zephyr (don't load real kernel) */
#endif

#ifndef MAX_MEMORY_MAP_ENTRIES
#define MAX_MEMORY_MAP_ENTRIES  32    /* Maximum memory map entries */
#endif

/*******************************************************************************
 * Debug Macros
 ******************************************************************************/

#if BOOTLOADER_DEBUG
    #define DEBUG_PRINT(msg) print_boot_message(msg)
    #define DEBUG_HEX(val) print_hex(val)
#else
    #define DEBUG_PRINT(msg) do {} while(0)
    #define DEBUG_HEX(val) do {} while(0)
#endif

/*******************************************************************************
 * Global Variables (extern declarations)
 ******************************************************************************/

extern struct gdt_descriptor gdt_table[];
extern struct gdt_pointer gdt_ptr;
extern struct zephyr_kernel_info zephyr_info;
extern struct boot_info boot_information;
extern struct memory_map_entry memory_map[];

#endif /* ZEPHYR_BOOTLOADER_H */