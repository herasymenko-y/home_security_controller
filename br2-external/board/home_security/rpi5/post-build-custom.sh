#!/bin/sh
set -e
mkdir -p "${BINARIES_DIR}/rpi-firmware/overlays"
cp -f "${BR2_EXTERNAL_HOME_SECURITY_PATH}"/board/home_security/rpi5/*.dtbo "${BINARIES_DIR}/rpi-firmware/overlays/"
