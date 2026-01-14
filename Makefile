#******************************************************************************
# Zephyr Bootloader Makefile
# 
# Builds a bootloader that loads at 0x9000, switches to protected mode,
# and jumps to Zephyr OS entry point at 2GB
#******************************************************************************

# Toolchain
CC = gcc
AS = as
LD = ld
OBJCOPY = objcopy
OBJDUMP = objdump

# Directories
SRC_DIR = .
BUILD_DIR = build
BIN_DIR = bin

# Target names
BOOTLOADER = zephyr_bootloader
BOOTLOADER_ELF = $(BUILD_DIR)/$(BOOTLOADER).elf
BOOTLOADER_BIN = $(BIN_DIR)/$(BOOTLOADER).bin
BOOTLOADER_MAP = $(BUILD_DIR)/$(BOOTLOADER).map

# Source files
C_SOURCES = zephyr_boot.c ap_main.c
ASM_SOURCES = boot_entry.s ap_entry.s
OBJECTS = $(C_SOURCES:%.c=$(BUILD_DIR)/%.o) $(ASM_SOURCES:%.s=$(BUILD_DIR)/%.o)

# Additional targets
AP_ENTRY_BIN = $(BIN_DIR)/ap_entry.bin

# Compiler flags
CFLAGS = -m32 -ffreestanding -fno-stack-protector -fno-builtin \
         -nostdlib -fno-pie -fno-pic -O2 -Wall -Wextra \
         -DBOOTLOADER_BUILD=1

# Assembler flags  
ASFLAGS = --32

# Linker flags
LDFLAGS = -m elf_i386 -nostdlib -static --gc-sections -Map=$(BOOTLOADER_MAP)

# Linker script
LINKER_SCRIPT = bootloader.ld

# Default target
all: directories $(BOOTLOADER_BIN) $(AP_ENTRY_BIN)

# Create build directories
directories:
	@mkdir -p $(BUILD_DIR) $(BIN_DIR)

# Link bootloader ELF
$(BOOTLOADER_ELF): $(OBJECTS) $(LINKER_SCRIPT)
	$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) $(OBJECTS) -o $@
	$(OBJDUMP) -D $@ > $(BUILD_DIR)/$(BOOTLOADER).dis

# Create binary image
$(BOOTLOADER_BIN): $(BOOTLOADER_ELF)
	$(OBJCOPY) -O binary $< $@
	@echo "Bootloader size: $$(wc -c < $@) bytes"
	@echo "Load address: 0x9000"
	@echo "Target Zephyr entry: 0x80000000"

# Create AP entry point binary (separate from main bootloader)
$(AP_ENTRY_BIN): $(BUILD_DIR)/ap_entry.o $(BUILD_DIR)/ap_main.o
	$(LD) $(LDFLAGS) -T ap_entry.ld $^ -o $(BUILD_DIR)/ap_entry.elf
	$(OBJCOPY) -O binary $(BUILD_DIR)/ap_entry.elf $@
	@echo "AP Entry size: $$(wc -c < $@) bytes"
	@echo "AP Load address: 0x9000 (SIPI vector 0x09)"

# Compile C sources
$(BUILD_DIR)/%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Assemble source files
$(BUILD_DIR)/%.o: %.s
	$(AS) $(ASFLAGS) $< -o $@

# Linker script already exists as bootloader.ld

# QEMU test script already exists as test_bootloader.sh
test-script:
	@chmod +x test_bootloader.sh

# Test targets
test: $(BOOTLOADER_BIN) test-script
	./test_bootloader.sh

# Create a detailed memory map
memory-map: $(BOOTLOADER_ELF)
	@echo "=== Zephyr Bootloader Memory Map ==="
	@echo "Load Address: 0x9000"
	@echo "GDT Location: 0x9400" 
	@echo "Stack: 0x8000 (grows down)"
	@echo "Zephyr Entry: 0x80000000 (2GB)"
	@echo ""
	@echo "=== Section Information ==="
	$(OBJDUMP) -h $(BOOTLOADER_ELF)
	@echo ""
	@echo "=== Symbol Table ==="
	$(OBJDUMP) -t $(BOOTLOADER_ELF) | grep -E "(bootloader_main|_start|protected_mode_entry)"

# Debug targets
debug: $(BOOTLOADER_BIN)
	@echo "Starting GDB debug session..."
	@echo "Bootloader loaded at 0x9000"
	@echo "Set breakpoint with: (gdb) b *0x9000"
	gdb -ex "target remote localhost:1234" -ex "set architecture i386" $(BOOTLOADER_ELF)

debug-server: $(BOOTLOADER_BIN)
	@echo "Starting QEMU with GDB server..."
	qemu-system-i386 -s -S -fda bootdisk.img -boot a -m 256M &

# Disassembly
disasm: $(BOOTLOADER_ELF)
	$(OBJDUMP) -D $(BOOTLOADER_ELF) > $(BUILD_DIR)/$(BOOTLOADER)_full.dis
	@echo "Full disassembly written to $(BUILD_DIR)/$(BOOTLOADER)_full.dis"

# Clean up
clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
	rm -f  bootdisk.img test_bootloader.sh

# Help
help:
	@echo "Zephyr Bootloader Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all          - Build bootloader binary"
	@echo "  test         - Test bootloader in QEMU"
	@echo "  debug        - Start GDB debugging session"
	@echo "  debug-server - Start QEMU with GDB server"
	@echo "  disasm       - Generate disassembly"
	@echo "  memory-map   - Show memory layout"
	@echo "  clean        - Clean build files"
	@echo "  help         - Show this help"
	@echo ""
	@echo "The bootloader loads at 0x9000, switches to protected mode,"
	@echo "and simulates jumping to Zephyr OS at 0x80000000 (2GB)"

.PHONY: all clean test debug debug-server disasm memory-map help directories test-script