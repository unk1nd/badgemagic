#!/bin/sh
# Build the firmware like build-fw.sh, but in a Docker container: for macOS, or Linux without bubblewrap.
# The compiler comes from an unverified community mirror, so the container has no network and no privileges,
# sees only the toolchain and the firmware folder, both read-only, and can write only to the build folder.
# Needs the Linux x86-64 toolchain in tools/toolchain/RISC-V_Embedded_GCC/
#   tools/build-fw-docker.sh [extra make arguments]
#   FW=fw-ota tools/build-fw-docker.sh SLOT=A
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
FW=${FW:-fw}
IMAGE=badge-fw-build
TOOLCHAIN="$ROOT/tools/toolchain"
[ -x "$TOOLCHAIN/RISC-V_Embedded_GCC/bin/riscv-none-embed-gcc" ] || { echo "no Linux toolchain in $TOOLCHAIN/RISC-V_Embedded_GCC" >&2; exit 1; }
# Without a git tag, use a stand-in. VERSION_ABBR must be 9 characters: the USB serial string in fw/src/usb/dev.c relies on it
if VERSION_ABBR=$(git -C "$ROOT/$FW" describe --abbrev=0 --tags 2>/dev/null); then
  VERSION=$(git -C "$ROOT/$FW" describe --tags --dirty)
else
  VERSION_ABBR=v0.0-dev0
  VERSION=$VERSION_ABBR-g$(git -C "$ROOT/$FW" describe --always --dirty)
  echo "no git tag, building as $VERSION" >&2
fi
# main.c holds the build mark (date and time), which the update tool uses to tell builds apart: compile it every time
[ "$FW" = fw ] && touch "$ROOT/fw/src/main.c"
mkdir -p "$ROOT/$FW/build-xecaz"
# the image is only Debian with make; the network is used here, never while the compiler runs
docker build -q --platform linux/amd64 -t "$IMAGE" - >/dev/null <<'DOCKERFILE'
FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c
RUN apt-get update && apt-get install -y --no-install-recommends make && rm -rf /var/lib/apt/lists/*
DOCKERFILE
docker run --rm --platform linux/amd64 --network none --read-only --tmpfs /tmp \
  --cap-drop ALL --security-opt no-new-privileges --user "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$TOOLCHAIN:/toolchain:ro" -v "$ROOT/$FW:/fw:ro" -v "$ROOT/$FW/build-xecaz:/fw/build-xecaz" -w /fw "$IMAGE" \
  make -j4 KEY_COUNT=2 LED_PIN_T_B6=1 BUILD_DIR=build-xecaz "VERSION=$VERSION" "VERSION_ABBR=$VERSION_ABBR" \
       PREFIX=/toolchain/RISC-V_Embedded_GCC/bin/riscv-none-embed- "$@"
# the effects scene begins at 0x34000 in the code flash (FX_OFFS in fw/src/main.c); 0x38000-0x70000 is the waiting area for a firmware update
if [ "$FW" = fw ]; then
  size=$(($(wc -c < "$ROOT/fw/build-xecaz/badgemagic-ch582.bin")))
  [ "$size" -le $((0x34000)) ] || { echo "IMAGE TOO BIG: $size bytes reaches the scene store at 0x34000" >&2; exit 1; }
  echo "firmware: $size of $((0x34000)) bytes, $((size * 100 / 0x34000)) % used, $((0x34000 - size)) free"
  # working memory: what is taken from the start; the rest is for the stack and for messages being received
  sym() { awk -v s="$1" 'index($0, "PROVIDE (" s " = ") { print $1; exit }' "$ROOT/fw/build-xecaz/badgemagic-ch582.map"; }
  start=$(sym _highcode_vma_start) used=$(sym _ebss) end=$(sym _eusrstack)
  if [ -n "$start" ] && [ -n "$used" ] && [ -n "$end" ]; then
    echo "memory:   $((used - start)) of $((end - start)) bytes, $(((used - start) * 100 / (end - start))) % used, $((end - used)) free"
  fi
fi
