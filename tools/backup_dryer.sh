#!/bin/sh
# Copyright (C) 2026  Hunter Laux
# This file may be distributed under the terms of the GNU GPLv3 license.
# Download the SH03's GD32 flash twice via the ESP, compare, keep one copy.
#   tools/backup_dryer.sh [host]      (asks for the web_server password)
# Saved as dumps/sh03_backup_<date>.bin.
set -eu
HOST=${1:-sh03-dryer.local}
DIR=$(dirname "$0")/../dumps
mkdir -p "$DIR"
printf 'web password for admin@%s: ' "$HOST"; stty -echo; read -r PW; stty echo; echo
TS=$(date +%Y%m%d-%H%M%S)
for n in a b; do
  echo "dump $n..."
  curl -fsS -u "admin:$PW" -o "$DIR/sh03_$TS.$n.bin" "http://$HOST/sh03/dump.bin"
done
A=$(sha256sum < "$DIR/sh03_$TS.a.bin" | cut -d' ' -f1)
B=$(sha256sum < "$DIR/sh03_$TS.b.bin" | cut -d' ' -f1)
SIZE=$(stat -c %s "$DIR/sh03_$TS.a.bin")
if [ "$A" != "$B" ] || [ "$SIZE" -ne 262144 ]; then
  echo "MISMATCH or short dump ($SIZE bytes): $A vs $B - check SWD wiring, try again" >&2
  exit 1
fi
rm "$DIR/sh03_$TS.b.bin"
OUT="$DIR/sh03_backup_$TS.bin"
mv "$DIR/sh03_$TS.a.bin" "$OUT"
echo "backup OK: $OUT  sha256 $A"
echo "Copy it somewhere safe (off this PC too)."
