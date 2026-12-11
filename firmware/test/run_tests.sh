#!/usr/bin/env bash
# Mic2MIDI: alle PC-Tests ohne Hardware. Aufruf aus dem Ordner firmware/:  ./test/run_tests.sh
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD=$(mktemp -d)

echo "== host_test: Tonhöhe, Latenz, Modi =="
g++ -O2 -std=c++17 -Wall -Wno-unused-function test/host_test.cpp -o "$BUILD/host_test"
"$BUILD/host_test"

echo
echo "== chord_test: Akkorderkennung mit künstlichen Gitarren- und Klavierakkorden =="
g++ -O2 -std=c++17 -Wall -Wno-unused-function test/chord_test.cpp -o "$BUILD/chord_test"
"$BUILD/chord_test"

echo
echo "== Gerätesimulation: komplette Firmware mit nachgebautem Mikro, Taste, USB-MIDI =="
# Firmware ohne Bluetooth übersetzen, Arduino-/ESP-Schnittstellen kommen aus test/sim/
sed 's#// \#define BLE_STACK 0#\#define BLE_STACK 0#' Mic2MIDI/Mic2MIDI.ino > "$BUILD/sim_fw.cpp"
g++ -O1 -std=gnu++2a -w -Itest/sim -IMic2MIDI -x c++ "$BUILD/sim_fw.cpp" -x c++ test/sim/sim_main.cpp -o "$BUILD/sim"
"$BUILD/sim"
