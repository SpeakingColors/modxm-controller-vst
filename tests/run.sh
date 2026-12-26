#!/bin/sh
# Runs the tests that need no JUCE: the sound model, the logic and window, the USB sound clock bridge.
set -e; cd "$(dirname "$0")/.."; t=${TMPDIR:-/tmp}; f="-std=c++17 -O1 -g -fsanitize=address,undefined"
c++ $f -o "$t/mx_model" tests/test_model.cpp && "$t/mx_model" data
c++ $f -o "$t/mx_data" tests/test_data.cpp && "$t/mx_data"
c++ $f -o "$t/mx_res" tests/test_resampler.cpp && "$t/mx_res"
c++ $f -o "$t/mx_ui" tests/test_ui.cpp && "$t/mx_ui" data 600
