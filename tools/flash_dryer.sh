#!/bin/sh
# Copyright (C) 2026  Hunter Laux
# This file may be distributed under the terms of the GNU GPLv3 license.
#
# Write a full firmware image to the dryer's GD32 through the ESP32-C6.
#   tools/flash_dryer.sh <image.bin> [host]
# e.g. our build:     tools/flash_dryer.sh firmware/build/sh03.bin
#      a backup:      tools/flash_dryer.sh dumps/sh03_backup_<date>.bin
#
# Needs two identical backups since the C6 booted (tools/backup_dryer.sh).
# Trailing blank (0xFF) 2 KiB pages are not sent, so a 256 KiB backup
# shrinks to the part in use; the C6 accepts up to 128 KiB. Only pages
# that differ are rewritten, every page is verified, and the GD32 is reset.
# The C6 flashes in the background; this script follows its status.
set -eu
IMG=$1
HOST=${2:-sh03-dryer.local}
[ -f "$IMG" ] || { echo "no such file: $IMG" >&2; exit 1; }
TMP=$(mktemp)
trap 'rm -f "$TMP"' EXIT
python3 - "$IMG" "$TMP" <<'EOF'
import sys
d = open(sys.argv[1], 'rb').read()
end = len(d)
while end >= 2048 and d[end - 2048:end] == b'\xff' * 2048:
    end -= 2048
open(sys.argv[2], 'wb').write(d[:max(end, 2048)])
EOF
SIZE=$(stat -c %s "$TMP")
[ "$SIZE" -le 131072 ] || { echo "image too large after trimming ($SIZE bytes)" >&2; exit 1; }
printf 'web password for admin@%s: ' "$HOST"; stty -echo; read -r PW; stty echo; echo
printf 'Flash %s (%s bytes after trimming) to the dryer? [y/N] ' "$IMG" "$SIZE"
read -r ok; [ "$ok" = y ] || exit 1
curl -fsS -u "admin:$PW" -X POST -d '' "http://$HOST/button/Arm%20firmware%20flash%20(60%20s)/press" >/dev/null
curl -sS -u "admin:$PW" -F "file=@$TMP;type=application/octet-stream" "http://$HOST/sh03/flash"
echo
last=""
while :; do
  st=$(curl -fsS -u "admin:$PW" "http://$HOST/text_sensor/Dryer%20Firmware" |
       python3 -c 'import json,sys; print(json.load(sys.stdin).get("state",""))')
  [ "$st" != "$last" ] && { echo "  $st"; last=$st; }
  case $st in
    flashed*) exit 0 ;;
    *FAILED*|refused*) exit 1 ;;
  esac
  sleep 3
done
