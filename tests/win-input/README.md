# Windows keyboard lifecycle regression

The production KeyboardState.hpp has no Win32 dependencies. Raw holds are indexed by physical key and device, checking normalized scan identity on release. Hook holds are separate; the adapter waits 40 ms to let Raw Input win normal delivery. A one-to-one history correlates cross-source downs by normalized VK/scan, wrap-safe system event time (30 ms), and receive age (1 s). Late matched downs cannot reopen released gestures; fallback ownership transfers without a rising edge. Same-source taps are never time-debounced. Async has an 80 ms release guard and repairs missed releases after 200 ms source silence.

Passed on macOS:

```sh
c++ -std=c++17 -O2 tests/win-input/keyboard_state_test.cpp -o /tmp/kurocat_win_input_test && /tmp/kurocat_win_input_test
```

Covers the reported duplicate sequences, fast taps from each source, delayed hook batches after two raw taps, multiple devices and removal, ownership transfer, reset, async hysteresis/recovery, invalid packets, E0/E1 normalization.

MinGW translation-unit compilation passed (existing NOMINMAX warning):

```sh
/opt/homebrew/bin/x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -c windows/src/main.cpp -o /tmp/kurocat_issue75_main.o
```

Windows 11 26H2 hardware verification is pending, including elevated targets, cloud desktops, rapid typing and keyboard hot unplug. Timing windows need real-device evaluation; compilation does not establish runtime behavior.
