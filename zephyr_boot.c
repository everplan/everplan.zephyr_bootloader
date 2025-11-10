/*******************************************************************************
 * Zephyr OS Bootloader - Based on ASA RAS Boot Code
 * 
 * This module loads at 0x9000, switches from real mode to protected mode,
 * and jumps to Zephyr OS entry point at 2GB (0x80000000)
 *
 * Memory Layout:
 * 0x9000     - This bootloader code (real mode entry)
 * 0x9400     - GDT and supporting data structures  
 * 0x9800     - Zephyr kernel image load area (if needed)
 * 0x80000000 - Zephyr OS entry point (2GB)
 ******************************************************************************/

#include <stdint.h>
#include <stdbool.h>

/* Memory layout constants */
#define BOOTLOADER_LOAD_ADDR   0x9000
#define GDT_BASE_ADDR          0x9400
#define ZEPHYR_ENTRY_POINT     0x80000000  /* 2GB */
#define ZEPHYR_MAGIC           0x5A455048   /* "ZEPH" */

/* Multi-core support - APIC/SIPI constants */
#define APIC_BASE_ADDR         0xFEE00000
#define APIC_ICR_LOW           0x300        /* Interrupt Command Register Low */
#define APIC_ICR_HIGH          0x310        /* Interrupt Command Register High */
#define APIC_ID_REG            0x020        /* APIC ID Register */

/* SIPI vector and timing constants (from ASA) */
#define SIPI_VECTOR            0x09         /* AP startup vector (0x9000) */
#define INIT_SIPI_DELAY_MS     10           /* 10ms delay after INIT */
#define SIPI_SIPI_DELAY_US     200          /* 200μs delay between SIPIs */
#define MAX_APS                16           /* Maximum Application Processors */

/* IPI delivery modes (from ASA implementation) */
#define DELIVERY_MODE_BITS_OFFSET    8
#define LEVEL_ASSERT_MASK            0x00004000
#define TRIGGER_MODE_LEVEL_MASK      0x00008000
#define DESTINATION_SHORTHAND_BITS_OFFSET 18

typedef enum {
    FIXED = 0,
    LOWEST_PRIORITY = 1,
    SMI = 2,
    RESERVED = 3,
    NMI = 4,
    INIT = 5,           /* INIT IPI mode */
    RESERVED1 = 6,
    STARTUP = 6,        /* SIPI mode */
    RESERVED2 = 7
} ipi_delivery_mode_t;

/* GDT segment descriptors */
#define GDT_NULL_DESC          0
#define GDT_CODE32_DESC        1  
#define GDT_DATA32_DESC        2
#define GDT_CODE16_DESC        3
#define GDT_ENTRIES            4

/* Segment selectors */
#define CODE32_SELECTOR        (GDT_CODE32_DESC * 8)
#define DATA32_SELECTOR        (GDT_DATA32_DESC * 8)
#define CODE16_SELECTOR        (GDT_CODE16_DESC * 8)

/* GDT Descriptor structure */
struct gdt_descriptor {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed));

/* GDT Pointer structure */
struct gdt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

/* Zephyr kernel info structure */
struct zephyr_info {
    uint32_t magic;
    uint32_t entry_point;
    uint32_t kernel_size;
    uint32_t reserved[5];
} __attribute__((packed));

/* Multi-core support structure */
struct multicore_info {
    uint8_t bsp_apic_id;        /* Bootstrap Processor APIC ID */
    uint8_t ap_count;           /* Number of Application Processors */
    uint8_t ap_apic_ids[MAX_APS]; /* AP APIC IDs */
    bool ap_started[MAX_APS];   /* AP startup status */
    uint32_t ap_entry_vector;   /* AP startup vector */
} __attribute__((packed));

/* Global variables (will be placed in .data section) */
static struct gdt_descriptor gdt_table[GDT_ENTRIES];
static struct gdt_pointer gdt_ptr;
static struct zephyr_info zephyr_kernel_info;
static struct multicore_info mcore_info;

/* Function prototypes */
void setup_gdt(void);
void enable_a20(void);
void switch_to_protected_mode(void);
void jump_to_zephyr(void);
void simulate_zephyr_entry(void);

/* Multi-core support functions */
void detect_application_processors(void);
void send_init_sipi_sipi(uint8_t ap_apic_id);
void start_application_processors(void);
uint32_t read_apic_register(uint16_t offset);
void write_apic_register(uint16_t offset, uint32_t value);
void delay_ms(uint32_t milliseconds);
void delay_us(uint32_t microseconds);

/* AP management functions (from ap_main.c) */
extern void bsp_initialize_ap_control(uint8_t total_ap_count);
extern bool bsp_wait_for_aps_ready(uint32_t timeout_ms);
extern void bsp_signal_start_zephyr(uint32_t zephyr_entry_addr);
extern void ap_initialize_local_apic(uint8_t ap_id);

/* Assembly helper functions - implemented in inline assembly */
static inline void load_gdt(struct gdt_pointer *gdt_ptr) {
    __asm__ volatile("lgdt %0" : : "m"(*gdt_ptr));
}

static inline void enable_protected_mode(void) {
    __asm__ volatile(
        "mov %%cr0, %%eax\n\t"
        "or $1, %%eax\n\t"
        "mov %%eax, %%cr0\n\t"
        : : : "eax"
    );
}

static inline void far_jump_protected(uint16_t selector, uint32_t offset) {
    __asm__ volatile(
        "ljmp %0, %1"
        :
        : "i"(selector), "i"(offset)
    );
}

static inline void set_segments(uint16_t data_selector) {
    __asm__ volatile(
        "mov %0, %%ax\n\t"
        "mov %%ax, %%ds\n\t"
        "mov %%ax, %%es\n\t"
        "mov %%ax, %%fs\n\t"
        "mov %%ax, %%gs\n\t"
        "mov %%ax, %%ss\n\t"
        :
        : "r"(data_selector)
        : "ax"
    );
}

/*******************************************************************************
 * Main bootloader entry point (called from real mode)
 ******************************************************************************/
void bootloader_main(void) {
    /* Initialize bootloader */
    setup_gdt();
    enable_a20();
    
    /* Initialize multi-core support */
    detect_application_processors();
    
    /* Simulate loading Zephyr kernel info */
    zephyr_kernel_info.magic = ZEPHYR_MAGIC;
    zephyr_kernel_info.entry_point = ZEPHYR_ENTRY_POINT;
    zephyr_kernel_info.kernel_size = 0x100000;  /* 1MB simulated kernel */
    
    /* Start Application Processors using INIT-SIPI-SIPI */
    start_application_processors();
    
    /* Switch to protected mode and jump to Zephyr */
    switch_to_protected_mode();
    
    /* We should never return here */
    while(1) {
        __asm__ volatile("hlt");
    }
}

/*******************************************************************************
 * Setup Global Descriptor Table (GDT)
 ******************************************************************************/
void setup_gdt(void) {
    /* Clear GDT table */
    for(int i = 0; i < GDT_ENTRIES; i++) {
        gdt_table[i].limit_low = 0;
        gdt_table[i].base_low = 0;
        gdt_table[i].base_mid = 0;
        gdt_table[i].access = 0;
        gdt_table[i].granularity = 0;
        gdt_table[i].base_high = 0;
    }
    
    /* NULL descriptor (entry 0) - already cleared */
    
    /* 32-bit Code segment (entry 1) */
    gdt_table[GDT_CODE32_DESC].limit_low = 0xFFFF;      /* Limit 0-15 */
    gdt_table[GDT_CODE32_DESC].base_low = 0x0000;       /* Base 0-15 */
    gdt_table[GDT_CODE32_DESC].base_mid = 0x00;         /* Base 16-23 */
    gdt_table[GDT_CODE32_DESC].access = 0x9A;           /* Present, Ring 0, Code, Readable */
    gdt_table[GDT_CODE32_DESC].granularity = 0xCF;     /* 4KB granularity, 32-bit, limit 16-19 */
    gdt_table[GDT_CODE32_DESC].base_high = 0x00;       /* Base 24-31 */
    
    /* 32-bit Data segment (entry 2) */
    gdt_table[GDT_DATA32_DESC].limit_low = 0xFFFF;      /* Limit 0-15 */
    gdt_table[GDT_DATA32_DESC].base_low = 0x0000;       /* Base 0-15 */
    gdt_table[GDT_DATA32_DESC].base_mid = 0x00;         /* Base 16-23 */
    gdt_table[GDT_DATA32_DESC].access = 0x92;           /* Present, Ring 0, Data, Writable */
    gdt_table[GDT_DATA32_DESC].granularity = 0xCF;     /* 4KB granularity, 32-bit, limit 16-19 */
    gdt_table[GDT_DATA32_DESC].base_high = 0x00;       /* Base 24-31 */
    
    /* 16-bit Code segment (entry 3) - for compatibility */
    gdt_table[GDT_CODE16_DESC].limit_low = 0xFFFF;      /* Limit 0-15 */
    gdt_table[GDT_CODE16_DESC].base_low = 0x0000;       /* Base 0-15 */
    gdt_table[GDT_CODE16_DESC].base_mid = 0x00;         /* Base 16-23 */
    gdt_table[GDT_CODE16_DESC].access = 0x9A;           /* Present, Ring 0, Code, Readable */
    gdt_table[GDT_CODE16_DESC].granularity = 0x0F;     /* 1B granularity, 16-bit, limit 16-19 */
    gdt_table[GDT_CODE16_DESC].base_high = 0x00;       /* Base 24-31 */
    
    /* Setup GDT pointer */
    gdt_ptr.limit = (sizeof(struct gdt_descriptor) * GDT_ENTRIES) - 1;
    gdt_ptr.base = (uint32_t)&gdt_table[0];
}

/*******************************************************************************
 * Enable A20 address line (required for >1MB access)
 ******************************************************************************/
void enable_a20(void) {
    /* Method 1: Fast A20 via port 0x92 */
    __asm__ volatile(
        "in $0x92, %%al\n\t"
        "or $2, %%al\n\t"
        "out %%al, $0x92\n\t"
        : : : "al"
    );
    
    /* Method 2: Keyboard controller (backup method) */
    __asm__ volatile(
        /* Wait for input buffer to be empty */
        "1:\n\t"
        "in $0x64, %%al\n\t"
        "test $2, %%al\n\t"
        "jnz 1b\n\t"
        
        /* Send command to write output port */
        "mov $0xD1, %%al\n\t"
        "out %%al, $0x64\n\t"
        
        /* Wait for input buffer to be empty */
        "2:\n\t"
        "in $0x64, %%al\n\t"
        "test $2, %%al\n\t"
        "jnz 2b\n\t"
        
        /* Enable A20 */
        "mov $0xDF, %%al\n\t"
        "out %%al, $0x60\n\t"
        : : : "al"
    );
}

/*******************************************************************************
 * Switch to protected mode and jump to Zephyr
 ******************************************************************************/
void switch_to_protected_mode(void) {
    /* Disable interrupts */
    __asm__ volatile("cli");
    
    /* Load GDT */
    load_gdt(&gdt_ptr);
    
    /* Enable protected mode */
    enable_protected_mode();
    
    /* Far jump to flush prefetch queue and load CS */
    __asm__ volatile(
        "ljmp %0, $pm_entry\n\t"
        "pm_entry:\n\t"
        : : "i"(CODE32_SELECTOR)
    );
    
    /* Now in protected mode - set up segment registers */
    set_segments(DATA32_SELECTOR);
    
    /* Jump to Zephyr entry point */
    jump_to_zephyr();
}

/*******************************************************************************
 * Jump to Zephyr OS entry point
 ******************************************************************************/
void jump_to_zephyr(void) {
    /* Validate Zephyr kernel info */
    if (zephyr_kernel_info.magic != ZEPHYR_MAGIC) {
        /* Invalid kernel - halt */
        while(1) __asm__ volatile("hlt");
    }
    
    /* Signal APs to start Zephyr if any are running */
    if (mcore_info.ap_count > 0) {
        bsp_signal_start_zephyr(zephyr_kernel_info.entry_point);
        delay_ms(10); /* Give APs time to receive signal */
    }
    
    /* For now, simulate Zephyr entry since we don't have actual kernel loaded */
    simulate_zephyr_entry();
    
    /* If we had a real kernel, we would do: */
    /*
    void (*zephyr_entry)(void) = (void(*)(void))zephyr_kernel_info.entry_point;
    zephyr_entry();
    */
}

/*******************************************************************************
 * Simulate Zephyr OS entry point (for demonstration)
 ******************************************************************************/
void simulate_zephyr_entry(void) {
    /* Simulate Zephyr kernel startup sequence */
    
    /* 1. Print boot message (simulated) */
    const char* boot_msg = "*** Zephyr OS Starting ***\n";
    
    /* 2. Initialize simulated kernel structures */
    static struct {
        uint32_t kernel_version;
        uint32_t memory_start;
        uint32_t memory_size;
        uint32_t num_threads;
        bool scheduler_running;
    } zephyr_kernel = {
        .kernel_version = 0x030500,  /* v3.5.0 */
        .memory_start = 0x80100000,  /* Start after kernel */
        .memory_size = 0x10000000,   /* 256MB */
        .num_threads = 1,            /* Initial thread */
        .scheduler_running = false
    };
    
    /* 3. Simulate kernel initialization phases */
    
    /* Phase 1: Hardware abstraction layer */
    zephyr_kernel.scheduler_running = false;
    
    /* Phase 2: Memory management setup */
    /* (In real Zephyr, this would setup page tables, heap, etc.) */
    
    /* Phase 3: Thread creation and scheduler startup */
    zephyr_kernel.scheduler_running = true;
    zephyr_kernel.num_threads = 2;  /* Main + idle thread */
    
    /* Phase 4: Application initialization */
    /* (In real Zephyr, this would start user applications) */
    
    /* 4. Simulate main kernel loop */
    uint32_t tick_count = 0;
    while(1) {
        /* Simulate scheduler tick */
        tick_count++;
        
        /* Simulate some kernel work every 1000 ticks */
        if (tick_count % 1000 == 0) {
            /* Simulate thread scheduling decisions */
            if (zephyr_kernel.num_threads < 10) {
                zephyr_kernel.num_threads++;
            }
        }
        
        /* Simulate idle - in real Zephyr this would be power management */
        if (tick_count % 10000 == 0) {
            __asm__ volatile("hlt");  /* Halt until interrupt */
        }
        
        /* Prevent infinite loop in simulation */
        if (tick_count > 100000) {
            break;
        }
    }
    
    /* Simulation complete - halt */
    while(1) {
        __asm__ volatile("hlt");
    }
}

/*******************************************************************************
 * Multi-core Support Functions - INIT-SIPI-SIPI Implementation
 ******************************************************************************/

/*
 * Read APIC register
 */
uint32_t read_apic_register(uint16_t offset) {
    volatile uint32_t *apic_reg = (volatile uint32_t*)(APIC_BASE_ADDR + offset);
    return *apic_reg;
}

/*
 * Write APIC register  
 */
void write_apic_register(uint16_t offset, uint32_t value) {
    volatile uint32_t *apic_reg = (volatile uint32_t*)(APIC_BASE_ADDR + offset);
    *apic_reg = value;
}

/*
 * Simple delay in milliseconds (rough timing)
 */
void delay_ms(uint32_t milliseconds) {
    for (uint32_t i = 0; i < milliseconds; i++) {
        delay_us(1000);
    }
}

/*
 * Simple delay in microseconds (rough timing)
 */
void delay_us(uint32_t microseconds) {
    /* Rough delay using busy loop - assumes ~1GHz CPU */
    for (uint32_t i = 0; i < microseconds * 1000; i++) {
        __asm__ volatile("nop");
    }
}

/*
 * Detect Application Processors (simplified simulation)
 */
void detect_application_processors(void) {
    /* Initialize multicore info structure */
    mcore_info.bsp_apic_id = read_apic_register(APIC_ID_REG) >> 24;
    mcore_info.ap_count = 0;
    mcore_info.ap_entry_vector = SIPI_VECTOR;
    
    /* Simulate detection of APs (in real implementation, would scan ACPI/MP tables) */
    /* For demonstration, assume 4-core system */
    uint8_t simulated_apic_ids[] = {1, 2, 3}; /* BSP is typically ID 0 */
    
    for (int i = 0; i < 3 && mcore_info.ap_count < MAX_APS; i++) {
        if (simulated_apic_ids[i] != mcore_info.bsp_apic_id) {
            mcore_info.ap_apic_ids[mcore_info.ap_count] = simulated_apic_ids[i];
            mcore_info.ap_started[mcore_info.ap_count] = false;
            mcore_info.ap_count++;
        }
    }
}

/*
 * Send INIT-SIPI-SIPI sequence to specific AP (based on ASA implementation)
 */
void send_init_sipi_sipi(uint8_t ap_apic_id) {
    uint32_t icr_high = ((uint32_t)ap_apic_id) << 24;
    uint32_t icr_low;
    
    /* Step 1: Send INIT IPI */
    write_apic_register(APIC_ICR_HIGH, icr_high);
    
    icr_low = (INIT << DELIVERY_MODE_BITS_OFFSET);
    icr_low |= LEVEL_ASSERT_MASK;
    icr_low |= TRIGGER_MODE_LEVEL_MASK;
    
    write_apic_register(APIC_ICR_LOW, icr_low);
    
    /* Step 2: Wait 10ms after INIT */
    delay_ms(INIT_SIPI_DELAY_MS);
    
    /* Step 3: Send first SIPI */
    write_apic_register(APIC_ICR_HIGH, icr_high);
    
    icr_low = mcore_info.ap_entry_vector;  /* Startup vector */
    icr_low |= (STARTUP << DELIVERY_MODE_BITS_OFFSET);
    icr_low |= LEVEL_ASSERT_MASK;
    
    write_apic_register(APIC_ICR_LOW, icr_low);
    
    /* Step 4: Wait 200μs between SIPIs */
    delay_us(SIPI_SIPI_DELAY_US);
    
    /* Step 5: Send second SIPI */
    write_apic_register(APIC_ICR_HIGH, icr_high);
    write_apic_register(APIC_ICR_LOW, icr_low);
}

/*
 * Start all Application Processors using INIT-SIPI-SIPI
 */
void start_application_processors(void) {
    if (mcore_info.ap_count == 0) {
        return; /* No APs detected */
    }
    
    /* Initialize AP control structure for BSP-AP communication */
    bsp_initialize_ap_control(mcore_info.ap_count);
    
    /* Send INIT-SIPI-SIPI to each AP */
    for (int i = 0; i < mcore_info.ap_count; i++) {
        send_init_sipi_sipi(mcore_info.ap_apic_ids[i]);
        
        /* Small delay between starting different APs */
        delay_ms(1);
    }
    
    /* Wait for all APs to signal ready (with 5 second timeout) */
    bool all_aps_ready = bsp_wait_for_aps_ready(5000);
    
    if (all_aps_ready) {
        /* Mark all APs as started */
        for (int i = 0; i < mcore_info.ap_count; i++) {
            mcore_info.ap_started[i] = true;
        }
    } else {
        /* Some APs failed to start - continue with BSP only */
        mcore_info.ap_count = 0;
    }
}

/*
 * AP Entry Point (called by APs after SIPI)
 * Note: This would be placed at 0x9000 for real APs to jump to
 */
void ap_entry_point(void) {
    /* AP-specific initialization */
    
    /* Load the same GDT as BSP */
    load_gdt(&gdt_ptr);
    
    /* Switch to protected mode */
    enable_protected_mode();
    
    /* Set up segments */
    set_segments(DATA32_SELECTOR);
    
    /* AP-specific setup for Zephyr */
    /* In real Zephyr, APs would:
     * 1. Set up their own stack
     * 2. Initialize local APIC
     * 3. Join the scheduler
     * 4. Wait for work from BSP
     */
    
    /* For simulation, just halt the AP */
    while(1) {
        __asm__ volatile("hlt");
    }
}

/*******************************************************************************
 * Boot signature and metadata (placed at end of module)
 ******************************************************************************/
struct boot_signature {
    uint32_t signature;      /* Boot signature */
    uint32_t version;        /* Bootloader version */
    uint32_t entry_point;    /* Entry point address */
    uint32_t checksum;       /* Simple checksum */
} __attribute__((packed)) boot_sig = {
    .signature = 0x544F4F42,    /* "BOOT" */
    .version = 0x00010000,      /* v1.0.0 */
    .entry_point = BOOTLOADER_LOAD_ADDR,
    .checksum = 0x12345678      /* Placeholder */
};