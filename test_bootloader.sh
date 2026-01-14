#!/bin/bash
# Test Zephyr Bootloader in QEMU

BOOTLOADER_BIN="bin/zephyr_bootloader.bin"

if [ ! -f "$BOOTLOADER_BIN" ]; then
    echo "Error: Bootloader binary not found. Run 'make' first."
    exit 1
fi

echo "Testing Zephyr Bootloader in QEMU..."
echo "Bootloader will load at 0x9000 and attempt to start Zephyr OS simulation"
echo "Press Ctrl+C to exit QEMU"

# Create a disk image with our bootloader
dd if=/dev/zero of=bootdisk.img bs=512 count=2880 2>/dev/null
dd if="$BOOTLOADER_BIN" of=bootdisk.img conv=notrunc 2>/dev/null

# Run in QEMU
qemu-system-i386 \
    -fda bootdisk.img \
    -boot a \
    -m 256M \
    -serial stdio \
    -monitor none \
    -display none \
    -no-reboot \
    -no-shutdown