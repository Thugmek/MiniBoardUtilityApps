#!/bin/bash
# Script to download STM32 HAL libraries from ST's GitHub repositories

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
LIB_DIR="$PROJECT_DIR/lib"

# Repository versions (check for latest at https://github.com/STMicroelectronics)
HAL_DRIVER_VERSION="v1.8.3"
CMSIS_DEVICE_VERSION="v2.6.10"
CMSIS_CORE_VERSION="v5.6.0_cm4"

echo "=== STM32F4 HAL Library Installer ==="
echo ""

# Create temporary directory
TMP_DIR=$(mktemp -d)
trap "rm -rf $TMP_DIR" EXIT

# Create lib directories
mkdir -p "$LIB_DIR/CMSIS/Include"
mkdir -p "$LIB_DIR/CMSIS/Device/ST/STM32F4xx/Include"
mkdir -p "$LIB_DIR/CMSIS/Device/ST/STM32F4xx/SVD"
mkdir -p "$LIB_DIR/STM32F4xx_HAL_Driver/Inc"
mkdir -p "$LIB_DIR/STM32F4xx_HAL_Driver/Src"

# Download STM32F4xx HAL Driver
echo "Downloading STM32F4xx HAL Driver ${HAL_DRIVER_VERSION}..."
HAL_URL="https://github.com/STMicroelectronics/stm32f4xx_hal_driver/archive/refs/tags/${HAL_DRIVER_VERSION}.tar.gz"
curl -sL "$HAL_URL" -o "$TMP_DIR/hal_driver.tar.gz"
tar -xzf "$TMP_DIR/hal_driver.tar.gz" -C "$TMP_DIR"
# GitHub creates directories with dashes instead of underscores
HAL_DIR="$TMP_DIR/stm32f4xx-hal-driver-${HAL_DRIVER_VERSION#v}"

echo "  Copying HAL driver files..."
cp -r "$HAL_DIR/Inc/"* "$LIB_DIR/STM32F4xx_HAL_Driver/Inc/"
cp -r "$HAL_DIR/Src/"* "$LIB_DIR/STM32F4xx_HAL_Driver/Src/"

# Download CMSIS Device F4
echo "Downloading CMSIS Device F4 ${CMSIS_DEVICE_VERSION}..."
CMSIS_DEVICE_URL="https://github.com/STMicroelectronics/cmsis_device_f4/archive/refs/tags/${CMSIS_DEVICE_VERSION}.tar.gz"
curl -sL "$CMSIS_DEVICE_URL" -o "$TMP_DIR/cmsis_device.tar.gz"
tar -xzf "$TMP_DIR/cmsis_device.tar.gz" -C "$TMP_DIR"
CMSIS_DEVICE_DIR="$TMP_DIR/cmsis-device-f4-${CMSIS_DEVICE_VERSION#v}"

echo "  Copying CMSIS device files..."
cp -r "$CMSIS_DEVICE_DIR/Include/"* "$LIB_DIR/CMSIS/Device/ST/STM32F4xx/Include/"

# Download CMSIS Core (from ARM CMSIS 5)
echo "Downloading CMSIS Core ${CMSIS_CORE_VERSION}..."
CMSIS_CORE_URL="https://github.com/STMicroelectronics/cmsis_core/archive/refs/tags/${CMSIS_CORE_VERSION}.tar.gz"
curl -sL "$CMSIS_CORE_URL" -o "$TMP_DIR/cmsis_core.tar.gz"
tar -xzf "$TMP_DIR/cmsis_core.tar.gz" -C "$TMP_DIR"
CMSIS_CORE_DIR="$TMP_DIR/cmsis-core-${CMSIS_CORE_VERSION#v}"

echo "  Copying CMSIS core files..."
cp -r "$CMSIS_CORE_DIR/Core/Include/"* "$LIB_DIR/CMSIS/Include/"

# Download SVD file for debugging
echo "Downloading SVD file for debugging..."
SVD_URL="https://raw.githubusercontent.com/posborne/cmsis-svd/master/data/STMicro/STM32F407.svd"
if curl -sL "$SVD_URL" -o "$LIB_DIR/CMSIS/Device/ST/STM32F4xx/SVD/STM32F407.svd"; then
    echo "  SVD file downloaded successfully"
else
    echo "  Warning: Could not download SVD file (debugging may have limited peripheral view)"
fi

echo ""
echo "=== Installation Complete ==="
echo ""
echo "Library structure:"
echo "  $LIB_DIR/CMSIS/Include/                    - ARM CMSIS core headers"
echo "  $LIB_DIR/CMSIS/Device/ST/STM32F4xx/Include/ - STM32F4 device headers"
echo "  $LIB_DIR/STM32F4xx_HAL_Driver/             - STM32F4 HAL driver"
echo ""
echo "Build the project with:"
echo "  cmake --preset stm32f407_debug"
echo "  cmake --build --preset stm32f407_debug"
