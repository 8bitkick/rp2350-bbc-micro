# Packed NuLA row experiment

The hardware profile of image d3f6cc8cca80ad56 showed 250685 us spent reading
6588 sampled RGB rows over 34.013679 s: 38.05 us per 964-byte row, about 92% of
sampled refill handler time. There were no refill misses or resyncs.

A general RGB dictionary encoder was tested and rejected for the hot path:
about 14500 Cortex-M33 instructions per row. Direct source-index packing was
cheaper (1640), but a complete 480-pixel row and palette exceeded one existing
244-byte SRAM row. Storing its palette in PSRAM would still require bus reads.

The selected path recognizes exact tripled output pixels (normal MODE 2). Its
160 indices and 16 RGB565 colours occupy 112 bytes of the existing classic SRAM
row. It does not approximate colours or change guest emulation. Mid-line palette
changes, cursor inversion, teletext and non-tripled rows use the existing RGB
PSRAM path. All eligible writes and reads use a short SRAM-only locked copy;
encoding and expansion occur outside the lock. Interrupts are disabled before
acquisition on either core. The firmware map confirms both critical helpers,
the lock/unlock callbacks, and memcpy are in SRAM. No PSRAM or flash access is
needed while holding the lock. The LCD's eight-row buffer and deadline checks
remain in place on core 0.

The status menu already saves/restores the first 240 classic rows and uses only
192 of them. That covers all overwritten cache data; the final 16 rows remain
untouched. The 61st word (classic end marker) is preserved. Screenshots and
ambient lighting use the same decoder, in the caller's existing buffer.

Local validation:
- ASan/UBSan: 81536 general codec rows and 100000 direct-index rows.
- Real packed cache: all 256 rows, packed/RGB transitions, 1000 menu restores,
  100000 concurrent publications. Passed ASan/UBSan and ThreadSanitizer.
- Real LCD refill functions with real packed decoder: 480000 LCD rows,
  coalesced IRQs of 1..9 lines, zero missed refills, 256000 SRAM-only reads.
- Existing deadline timing tests retain active-buffer protection under overload.
  Their synthetic copy delays are not hardware measurements.
- Native complete-frame, RAM and final RGB comparisons with the preserved
  pre-cache bridge: Lander options 3 and 4 (2505 frames each), Solid Elite
  title/F0/flight (4004 frames), bitmap and teletext (299 frames each), exact.
- Cortex-M33 QEMU: 50 emulated seconds each of Lander options 3 and 4, bounded
  2490368-byte big allocator. Per-row comparison with original RGB rendering
  passed. Option 4 matches preserved pre-cache hash 9336e4c7; both final RGB
  images match native. Packed writes 167864 and 152576, zero RGB fallbacks.
- QEMU microbenchmark of the actual codec: 1891 encode / 1401 decode instructions
  per row. These are instruction counts, not Presto timings or a speed prediction.

Hardware remains required: options 3/4, sound, menus/resume, repeated mode changes,
ordinary Solid Elite. New nula_perf version 2 counts packed_reads and rgb_reads;
read_us includes snapshot and decode work. Require stable refill_misses and
lcd_resyncs and compare settled speed and memory. Preserve the clean baseline.
