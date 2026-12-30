Documentation:

- [Picocomputer](https://picocomputer.github.io)
- [Examples](https://github.com/picocomputer/examples)
- [llvm-mos](https://llvm-mos.org/)

Rules:

- CMake is the build system.
- llvm-mos is the compiler. The program is C, without malloc() or printf().
- int is 16 bits.
- `python3 tests/run.py` runs the tests, after a build.
- Hardware tests need a Picocomputer with WiFi: the emulator has no modem.
