/*******************************************************************************
 * Application Processor Main Entry (C Code)
 * 
 * This code runs on each Application Processor after it has switched to
 * protected mode. Each AP runs this independently and coordinates with
 * the BSP for Zephyr kernel initialization.
 ******************************************************************************/

#include "zephyr_bootloader.h"
#include <stdint.h>
#include <stdbool.h>

/* AP-specific constants */
#define AP_STACK_SIZE           0x1000      /* 4KB stack per AP */
#define AP_MAX_WAIT_LOOPS       10000000    /* Maximum wait cycles */
#define AP_SYNC_MAGIC           0x41505359   /* "APSY" - AP Sync magic */

/* AP state enumeration */
typedef enum {
    AP_STATE_STARTING = 0,
    AP_STATE_READY = 1,
    AP_STATE_RUNNING = 2,
    AP_STATE_WAITING = 3,
    AP_STATE_ERROR = 4
} ap_state_t;

/* AP control structure (shared between BSP and APs) */
struct ap_control {
    volatile uint32_t magic;                /* Sync magic number */
    volatile uint8_t total_aps;            /* Total number of APs */
    volatile uint8_t ready_aps;            /* Number of ready APs */
    volatile ap_state_t ap_states[MAX_APPLICATION_PROCESSORS]; /* Per-AP states */
    volatile uint32_t bsp_command;         /* Command from BSP */
    volatile uint32_t zephyr_entry_point;  /* Zephyr entry address */
    volatile bool start_zephyr;           /* Signal to start Zephyr */
} __attribute__((packed));

/* Global AP control structure (placed at known address) */
static volatile struct ap_control *ap_ctrl = (volatile struct ap_control*)0x7000;

/* Function prototypes */
uint8_t get_apic_id(void);
void ap_notify_ready(uint8_t ap_id);
void ap_wait_for_bsp_command(uint8_t ap_id);
void ap_jump_to_zephyr(void);

/*******************************************************************************
 * AP Main Entry Point (called from assembly)
 ******************************************************************************/
void ap_main_entry(void) {
    uint8_t ap_id;
    uint32_t wait_count = 0;
    
    /* Get our APIC ID */
    ap_id = get_apic_id();
    
    /* Validate AP control structure */
    if (ap_ctrl->magic != AP_SYNC_MAGIC) {
        /* BSP hasn't initialized control structure yet - wait */
        while (ap_ctrl->magic != AP_SYNC_MAGIC && wait_count < AP_MAX_WAIT_LOOPS) {
            wait_count++;
            __asm__ volatile("pause"); /* CPU hint for spin-wait */
        }
        
        if (ap_ctrl->magic != AP_SYNC_MAGIC) {
            /* BSP failed to initialize - error state */
            ap_ctrl->ap_states[ap_id] = AP_STATE_ERROR;
            goto ap_error_halt;
        }
    }
    
    /* Set our state to starting */
    ap_ctrl->ap_states[ap_id] = AP_STATE_STARTING;
    
    /* AP-specific initialization */
    ap_initialize_local_apic(ap_id);
    
    /* Set state to ready and notify BSP */
    ap_ctrl->ap_states[ap_id] = AP_STATE_READY;
    ap_notify_ready(ap_id);
    
    /* Wait for BSP to signal Zephyr startup */
    ap_wait_for_bsp_command(ap_id);
    
    /* Check if we should start Zephyr */
    if (ap_ctrl->start_zephyr && ap_ctrl->zephyr_entry_point != 0) {
        ap_jump_to_zephyr();
    }
    
    /* If we reach here, something went wrong */
ap_error_halt:
    ap_ctrl->ap_states[ap_id] = AP_STATE_ERROR;
    while(1) {
        __asm__ volatile("hlt");
    }
}

/*******************************************************************************
 * Get APIC ID of current processor
 ******************************************************************************/
uint8_t get_apic_id(void) {
    volatile uint32_t *apic_id_reg = (volatile uint32_t*)(APIC_BASE_ADDR + APIC_ID_REG);
    return (uint8_t)((*apic_id_reg) >> 24);
}

/*******************************************************************************
 * Initialize Local APIC for this AP
 ******************************************************************************/
void ap_initialize_local_apic(uint8_t ap_id) {
    volatile uint32_t *apic_spurious = (volatile uint32_t*)(APIC_BASE_ADDR + APIC_SPURIOUS_REG);
    
    /* Enable Local APIC */
    *apic_spurious = 0x100 | 0xFF;  /* Enable APIC + spurious vector 0xFF */
    
    /* Additional APIC setup would go here in real implementation */
    /* - Set up local timer
     * - Configure interrupt handling
     * - Set up thermal monitoring
     * - etc.
     */
}

/*******************************************************************************
 * Notify BSP that this AP is ready
 ******************************************************************************/
void ap_notify_ready(uint8_t ap_id) {
    /* Atomically increment ready AP counter */
    __asm__ volatile(
        "lock incb %0"
        : "+m" (ap_ctrl->ready_aps)
        :
        : "memory"
    );
    
    /* Memory barrier to ensure state is visible */
    __asm__ volatile("mfence" ::: "memory");
}

/*******************************************************************************
 * Wait for BSP command to proceed
 ******************************************************************************/
void ap_wait_for_bsp_command(uint8_t ap_id) {
    uint32_t wait_count = 0;
    
    /* Set state to waiting */
    ap_ctrl->ap_states[ap_id] = AP_STATE_WAITING;
    
    /* Wait for BSP to signal start */
    while (!ap_ctrl->start_zephyr && wait_count < AP_MAX_WAIT_LOOPS) {
        wait_count++;
        __asm__ volatile("pause");
        
        /* Check for errors */
        if (ap_ctrl->bsp_command == 0xDEAD) {
            /* BSP signaled error - halt */
            ap_ctrl->ap_states[ap_id] = AP_STATE_ERROR;
            return;
        }
    }
    
    if (!ap_ctrl->start_zephyr) {
        /* Timeout waiting for BSP */
        ap_ctrl->ap_states[ap_id] = AP_STATE_ERROR;
    }
}

/*******************************************************************************
 * Jump to Zephyr OS (AP version)
 ******************************************************************************/
void ap_jump_to_zephyr(void) {
    /* Set state to running */
    uint8_t ap_id = get_apic_id();
    ap_ctrl->ap_states[ap_id] = AP_STATE_RUNNING;
    
    /* Memory barrier before jumping */
    __asm__ volatile("mfence" ::: "memory");
    
    /* Jump to Zephyr entry point */
    void (*zephyr_ap_entry)(uint8_t ap_id) = (void(*)(uint8_t))ap_ctrl->zephyr_entry_point;
    
    /* In real Zephyr, would pass:
     * - AP ID
     * - Pointer to boot info
     * - Pointer to AP-specific data
     */
    
    zephyr_ap_entry(ap_id);
    
    /* Should never return */
    while(1) {
        __asm__ volatile("hlt");
    }
}

/*******************************************************************************
 * BSP Functions for AP Management
 * (These run on the Bootstrap Processor)
 ******************************************************************************/

/*******************************************************************************
 * Initialize AP control structure (called by BSP)
 ******************************************************************************/
void bsp_initialize_ap_control(uint8_t total_ap_count) {
    /* Clear control structure */
    for (int i = 0; i < sizeof(struct ap_control); i++) {
        ((volatile uint8_t*)ap_ctrl)[i] = 0;
    }
    
    /* Initialize control structure */
    ap_ctrl->magic = AP_SYNC_MAGIC;
    ap_ctrl->total_aps = total_ap_count;
    ap_ctrl->ready_aps = 0;
    ap_ctrl->bsp_command = 0;
    ap_ctrl->zephyr_entry_point = 0;
    ap_ctrl->start_zephyr = false;
    
    /* Initialize all AP states to starting */
    for (int i = 0; i < MAX_APPLICATION_PROCESSORS; i++) {
        ap_ctrl->ap_states[i] = AP_STATE_STARTING;
    }
    
    /* Memory barrier to ensure structure is visible to APs */
    __asm__ volatile("mfence" ::: "memory");
}

/*******************************************************************************
 * Wait for all APs to be ready (called by BSP)
 ******************************************************************************/
bool bsp_wait_for_aps_ready(uint32_t timeout_ms) {
    uint32_t wait_count = 0;
    uint32_t max_wait = timeout_ms * 1000; /* Rough conversion to loops */
    
    while (ap_ctrl->ready_aps < ap_ctrl->total_aps && wait_count < max_wait) {
        wait_count++;
        __asm__ volatile("pause");
        
        /* Check for AP errors */
        for (int i = 0; i < ap_ctrl->total_aps; i++) {
            if (ap_ctrl->ap_states[i] == AP_STATE_ERROR) {
                return false; /* AP failed to start */
            }
        }
    }
    
    return (ap_ctrl->ready_aps == ap_ctrl->total_aps);
}

/*******************************************************************************
 * Signal APs to start Zephyr (called by BSP)
 ******************************************************************************/
void bsp_signal_start_zephyr(uint32_t zephyr_entry_addr) {
    /* Set Zephyr entry point */
    ap_ctrl->zephyr_entry_point = zephyr_entry_addr;
    
    /* Memory barrier */
    __asm__ volatile("mfence" ::: "memory");
    
    /* Signal all APs to start */
    ap_ctrl->start_zephyr = true;
    
    /* Memory barrier */
    __asm__ volatile("mfence" ::: "memory");
}