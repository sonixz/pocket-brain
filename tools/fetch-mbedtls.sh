#!/usr/bin/env bash
# Fetches mbedTLS (the TLS library ESP-IDF ships) for host builds of pb_tls,
# pbsim and the tests, checks the release archive's SHA-256, and builds the
# static libraries. Usage: tools/fetch-mbedtls.sh <dir>
set -euo pipefail
VERSION=3.6.6
# SHA-256 published on https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.6
SHA256=8fb65fae8dcae5840f793c0a334860a411f884cc537ea290ce1c52bb64ca007a
DEST=${1:?usage: fetch-mbedtls.sh <dir>}
SRC="$DEST/mbedtls-$VERSION"

if [ ! -f "$SRC/library/libmbedtls.a" ]; then
  mkdir -p "$DEST"
  archive="$DEST/mbedtls-$VERSION.tar.bz2"
  if [ ! -f "$archive" ]; then
    curl -sSLf -o "$archive.part" \
      "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$VERSION/mbedtls-$VERSION.tar.bz2"
    mv "$archive.part" "$archive"
  fi
  echo "$SHA256  $archive" | sha256sum -c --quiet - || {
    echo "fetch-mbedtls: checksum mismatch, refusing to build" >&2
    rm -f "$archive"
    exit 1
  }
  rm -rf "$SRC"
  tar -xjf "$archive" -C "$DEST"
  make -s -C "$SRC" -j"$(nproc)" lib >/dev/null
fi
echo "fetch-mbedtls: mbedTLS $VERSION ready in $SRC"
