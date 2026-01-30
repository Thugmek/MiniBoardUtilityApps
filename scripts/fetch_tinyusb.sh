#!/bin/bash
# Script to download TinyUSB library

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
LIB_DIR="$PROJECT_DIR/lib"

TINYUSB_VERSION="0.17.0"

echo "=== TinyUSB Library Installer ==="
echo ""

TMP_DIR=$(mktemp -d)
trap "rm -rf $TMP_DIR" EXIT

mkdir -p "$LIB_DIR/tinyusb"

echo "Downloading TinyUSB ${TINYUSB_VERSION}..."
TINYUSB_URL="https://github.com/hathach/tinyusb/archive/refs/tags/${TINYUSB_VERSION}.tar.gz"
curl -sL "$TINYUSB_URL" -o "$TMP_DIR/tinyusb.tar.gz"
tar -xzf "$TMP_DIR/tinyusb.tar.gz" -C "$TMP_DIR"
TINYUSB_DIR="$TMP_DIR/tinyusb-${TINYUSB_VERSION}"

echo "  Copying TinyUSB source files..."
cp -r "$TINYUSB_DIR/src/"* "$LIB_DIR/tinyusb/"

echo ""
echo "=== TinyUSB Installation Complete ==="
