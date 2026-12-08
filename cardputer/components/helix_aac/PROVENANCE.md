# Helix AAC-LC decoder

Source: https://github.com/pschatzmann/arduino-libhelix
Commit: 1c98fa0739f846d08918a292d959003196ff400e
Files copied from src/libhelix-aac, plus utils/helix_memory.h.
Original RealNetworks copyright notices are retained. See RPSL.txt for terms.
No Arduino/C++ wrapper is included. A project-local C allocator and minimal
ConfigHelix.h disable SBR to keep AAC-LC memory bounded on no-PSRAM Cardputer.
Complete copied/modified source is distributed with the firmware package.
The upstream repository's top-level license document is also retained as
UPSTREAM-COPYING.txt; original RealNetworks code carries its own RPSL notice.
