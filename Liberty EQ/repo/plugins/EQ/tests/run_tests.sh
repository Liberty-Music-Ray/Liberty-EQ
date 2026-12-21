#!/bin/sh
# Builds and runs the offline sound-engine tests (Linux or macOS, g++).
set -e
cd "$(dirname "$0")"
g++ -std=c++17 -O2 -Wall -Wextra -pthread -o dsp_test dsp_test.cpp ../source/dsp/engine.cpp
./dsp_test
g++ -std=c++17 -O2 -pthread -o presets_test presets_test.cpp ../source/presets.cpp ../source/dsp/engine.cpp
./presets_test
g++ -std=c++17 -O2 -Wall -Wextra -o history_test history_test.cpp
./history_test
