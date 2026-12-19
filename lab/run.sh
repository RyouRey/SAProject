#!/bin/sh
# Menjalankan lab di layar virtual :9. Pakai: sh run.sh [detik] [binary]
# Kendali dari luar: DISPLAY=:9 xdotool key Return ; screenshot: import -display :9 -window root shot.png
WORK=${LAB_DIR:-$HOME/salab}
cd "$WORK"
pgrep Xvfb >/dev/null || (Xvfb :9 -screen 0 1280x720x24 >/tmp/xvfb.log 2>&1 &)
sleep 1
# ALSOFT_DRIVERS=null wajib di mesin tanpa kartu suara: tanpa perangkat suara, OALService (kode audio game)
# membebaskan OALSource yang masih ada di activeSources -> use-after-free -> crash acak di mana-mana.
export DISPLAY=:9 GTASA_DATA=$WORK/gamedata XDG_DATA_HOME=$WORK/user ALSOFT_DRIVERS=null
exec timeout "${1:-300}" "${2:-$WORK/gtasa-android-matching/build/linux/gtasa}"
