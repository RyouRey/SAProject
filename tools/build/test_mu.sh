#!/bin/sh
# Tes ModernUI di PC (x86_64, g++): menggambar semua layar ke /tmp/*.ppm dan memeriksa alur menu
set -e; cd "$(dirname "$0")/../../In-App/ModernUI/test"
cat host_head.inc host_game.inc host_main.inc host_mods.inc host_sau.inc > /tmp/mu_host.cpp
g++ -std=c++17 -O1 -DMU_TEST_DIR='"/tmp"' -I../src /tmp/mu_host.cpp -lz -ldl -rdynamic -o /tmp/mu_host
/tmp/mu_host 2400 1080 && /tmp/mu_host 1600 720
