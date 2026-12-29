#!/bin/sh
# Builds the X4 firmware with its own PlatformIO home, so the toolchain of other
# projects on this machine (e.g. the LilyGo T5 firmware) is never touched.
#   kiiko/build.sh                      build
#   kiiko/build.sh -t upload            build and flash
#   KIIKO_ENV=default kiiko/build.sh    another PlatformIO environment
set -e
cd "$(dirname "$0")/.."
export PLATFORMIO_CORE_DIR="${KIIKO_PIO_HOME:-$HOME/.platformio-x4}"
if [ "$(uname -s)-$(uname -m)" = "Darwin-x86_64" ]; then
  export UV_CONSTRAINT="$PWD/kiiko/uv-constraints.txt"
fi

# Same PlatformIO version as CrossPoint's release workflow. Newer ones bring an
# SCons that this ESP32 platform deletes in the middle of the build.
VERSION=6.1.19
CORE="$PLATFORMIO_CORE_DIR/core-$VERSION"
if [ ! -x "$CORE/bin/pio" ]; then
  python3 -m venv "$CORE"
  "$CORE/bin/pip" install -q "https://github.com/pioarduino/platformio-core/archive/refs/tags/v$VERSION.zip"
fi
# The platform keeps a second copy for its own steps; hold it at the same version.
PENV="$PLATFORMIO_CORE_DIR/penv/bin"
if [ -x "$PENV/pio" ] && ! "$PENV/pio" --version | grep -q "$VERSION"; then
  "$PENV/python" -m pip --version >/dev/null 2>&1 || "$PENV/python" -m ensurepip >/dev/null
  "$PENV/python" -m pip install -q "pioarduino==$VERSION"
fi
exec "$CORE/bin/pio" run -e "${KIIKO_ENV:-kiiko}" "$@"
