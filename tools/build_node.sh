#!/usr/bin/env bash
# ARMOR-NODE-HMI - builds the firmware of one panel in the official ESP-IDF container.
# Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#
#   tools/build_node.sh generic                # the UNIVERSAL image for the Guition JC1060P470C (chip revision 3.x): no panel's data inside, writes dist/generic-jc1060-rev3.bin
#   tools/build_node.sh salon                  # reads secrets/salon.conf, writes dist/salon-jc1060-rev3.bin
#
# The boards are jc1060-rev3 (ESP32-P4 revision 3.x) and jc1060-rev1 (revision 1.x), both with the new panel of the Guition JC1060P470C. An image is for ONE board: flash it only there.
#
# secrets/<node>.conf holds that panel's own settings (its identity, its broker password, and anything else that differs from the defaults) as CONFIG_ lines; write it by hand
# from secrets/node.conf.example. It is git-ignored: a password never enters the repository. Run it from Linux, or from WSL on Windows (Docker needed). The result is ONE merged
# image, flashed at address 0.
#
# The build needs Internet the first time (ESP-IDF's component manager fetches the components of main/idf_component.yml and components/p4_board/idf_component.yml).
set -euo pipefail
NODE="${1:-}"
BOARD="${2:-jc1060-rev3}"
[[ "$NODE" =~ ^[a-z0-9][a-z0-9_-]{0,63}$ ]] || { echo "usage: build_node.sh NODE_ID [jc1060-rev3|jc1060-rev1]   (lowercase letters, digits, - and _)" >&2; exit 2; }
[[ "$BOARD" == "jc1060-rev3" || "$BOARD" == "jc1060-rev1" ]] || { echo "the board is jc1060-rev3 or jc1060-rev1, not '$BOARD'" >&2; exit 2; }
EXTRA=""
if [[ "$BOARD" == "jc1060-rev1" ]]; then EXTRA=";variants/rev1"; fi
IMAGE="$NODE-$BOARD"
IDF_IMAGE="${ARMOR_IDF_IMAGE:-espressif/idf:v5.5.5}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONF="secrets/$NODE.conf"
DEFAULTS="sdkconfig.defaults;sdkconfig.board.jc1060$EXTRA;$CONF"
if [[ "$NODE" == "generic" ]]; then
  # The universal image: the same firmware for every panel. Name, address, Wi-Fi, server and users are set in each panel's own web page. secrets/generic.conf, if it exists
  # (write it by hand), holds the fleet secret from which each board's set-up code is derived using its MAC.
  DEFAULTS="sdkconfig.defaults;sdkconfig.board.jc1060$EXTRA"
  # The fleet secret goes into the image only when asked for (ARMOR_WITH_FLEET_SECRET=1): an image that holds it gives the set-up code of every board to whoever reads it, so it is for the owner's own
  # boards, is named *-local.bin and is never published. Without the variable the image is the public one and holds no secret.
  if [[ "${ARMOR_WITH_FLEET_SECRET:-0}" == "1" ]]; then
    [[ -f "$ROOT/secrets/generic.conf" ]] || { echo "ARMOR_WITH_FLEET_SECRET=1 needs secrets/generic.conf" >&2; exit 1; }
    DEFAULTS="$DEFAULTS;secrets/generic.conf"
    IMAGE="$NODE-$BOARD-local"
    echo "WARNING: this image holds the fleet secret. It is for your own boards only (dist/$IMAGE.bin): never publish it." >&2
  fi
else
  [[ -f "$ROOT/$CONF" ]] || { echo "missing $CONF - copy secrets/node.conf.example to $CONF and edit it, or build the universal image: tools/build_node.sh generic" >&2; exit 1; }
  grep -q "CONFIG_ARMOR_NODE_ID=\"$NODE\"" "$ROOT/$CONF" || { echo "$CONF must set CONFIG_ARMOR_NODE_ID=\"$NODE\"" >&2; exit 1; }
fi

DOCKER="docker"
docker info >/dev/null 2>&1 || DOCKER="sudo docker"
mkdir -p "$ROOT/dist" "$ROOT/build"
# The build runs as the caller so no file in the tree ends up owned by root; HOME is a scratch directory for idf.py.
# The machine keeps answering while it builds: the container sees only 4 cores (ARMOR_BUILD_CPUSET, default 0-3).
$DOCKER run --rm --cpuset-cpus="${ARMOR_BUILD_CPUSET:-0-3}" -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$ROOT":/project -w /project "$IDF_IMAGE" bash -c "
  set -e
  BUILD=build/$IMAGE
  idf.py -B \$BUILD -D SDKCONFIG=\$BUILD/sdkconfig -D 'SDKCONFIG_DEFAULTS=$DEFAULTS' set-target esp32p4 >/dev/null
  idf.py -B \$BUILD -D SDKCONFIG=\$BUILD/sdkconfig -D 'SDKCONFIG_DEFAULTS=$DEFAULTS' build
  # Where the static memory of the image goes (measured by the linker, not on a board): totals, per library, per file and the largest variables in the internal and external RAM.
  { idf.py -B \$BUILD size; idf.py -B \$BUILD size-components; idf.py -B \$BUILD size-files; echo 'largest variables (address, bytes, kind, name)'; riscv32-esp-elf-nm -C -S --size-sort -r \$BUILD/armor_hmi.elf | grep -E '^[0-9a-f]+ [0-9a-f]+ [bBdDsSgG] ' > \$BUILD/variables.txt; head -n 120 \$BUILD/variables.txt; grep -E '^CONFIG_(SPIRAM|FREERTOS_TASK_CREATE|CACHE_L2|MBEDTLS_CUSTOM|LV_USE_CUSTOM_MALLOC)' \$BUILD/sdkconfig; } > \$BUILD/size.txt
  # A budget for the static data in the internal memory (.data and .bss): raising it is a decision.
  static_bytes=\$(riscv32-esp-elf-size -A \$BUILD/armor_hmi.elf | awk '\$1 == \".dram0.data\" || \$1 == \".dram0.bss\" { sum += \$2 } END { print sum + 0 }')
  echo \"static data in the internal memory: \$static_bytes bytes (budget 49152)\" | tee -a \$BUILD/size.txt
  [ \$static_bytes -gt 0 ] && [ \$static_bytes -le 49152 ] || { echo STATIC_RAM=FAIL >&2; exit 1; }
  cd \$BUILD
  python -m esptool --chip esp32p4 merge_bin -o /project/dist/$IMAGE.bin @flash_args
"
# A public (generic, no-secret) image must hold neither the fleet secret nor a set-up code, whatever a defaults file or the environment added to it: the result is read, not assumed.
if [[ "$NODE" == "generic" && "${ARMOR_WITH_FLEET_SECRET:-0}" != "1" ]] && grep -Eq '^CONFIG_ARMOR_(FLEET_SECRET|SETUP_CODE)="[^"]+"' "$ROOT/build/$IMAGE/sdkconfig"; then
  echo "REFUSED: dist/$IMAGE.bin was built with a fleet secret or a set-up code (see build/$IMAGE/sdkconfig). Do not publish it; remove the secret from the defaults and build again." >&2
  exit 1
fi
ls -l "$ROOT/dist/$IMAGE.bin"
sha256sum "$ROOT/dist/$IMAGE.bin" | cut -d' ' -f1 | sed "s/^/sha256 /"
echo "flash it (to a $BOARD board only) with: python -m esptool --chip esp32p4 -p COMx write_flash 0x0 dist/$IMAGE.bin"
