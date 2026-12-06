#ifndef BEEBJIT_MEMORY_ACCESS_H
#define BEEBJIT_MEMORY_ACCESS_H

#include <stdint.h>

struct asm_uop;

struct memory_access {
  uint8_t* p_mem_read;
  uint8_t* p_mem_write;
#if BEEBJIT_BANK_INTERPRET
  uint64_t bank_last_switch_ticks;
  uint64_t bank_window_ticks;
  uint16_t bank_switches;
  uint8_t bank_hot;
  uint32_t bank_hot_entries, bank_cool_entries;
#endif
#if BEEBJIT_BANK_POINTERS
  const uint8_t* p_sideways_read;
#if BEEBJIT_BANK_POINTER_TABLE
  const uint8_t* read_regions[4];
#endif
#endif

  void* p_callback_obj;
  int (*memory_is_always_ram)(void* p, uint16_t addr);
  uint16_t (*memory_read_needs_callback_from)(void* p);
  uint16_t (*memory_write_needs_callback_from)(void* p);
  int (*memory_read_needs_callback)(void* p, uint16_t addr);
  int (*memory_write_needs_callback)(void* p, uint16_t addr);

  uint8_t (*memory_read_callback)(void* p,
                                  uint16_t addr,
                                  uint16_t pc,
                                  int do_tick_callback);
  /* The memory write callback is permitted to change the ranges that require
   * callbacks. It returns non-zero if it did this.
   */
  int (*memory_write_callback)(void* p,
                               uint16_t addr,
                               uint8_t val,
                               uint16_t pc,
                               int do_tick_callback);

  /* JIT integration. */
  uint32_t (*memory_get_read_jit_encoding)(void* p,
                                           struct asm_uop* p_uops,
                                           int* p_ends_block,
                                           uint32_t* p_extra_cycles,
                                           uint32_t num_uops,
                                           uint16_t addr_6502,
                                           int do_accurate_timings);
  uint32_t (*memory_get_write_jit_encoding)(void* p,
                                            struct asm_uop* p_uops,
                                            int* p_ends_block,
                                            uint32_t* p_extra_cycles,
                                            uint32_t num_uops,
                                            uint16_t addr_6502,
                                            int do_accurate_timings);

  void* p_last_tick_callback_obj;
  void (*memory_client_last_tick_callback)(void* p);
};

/* Instruction/data byte access for the host pointer-mapping prototype.
 * Hardware callbacks remain the caller's responsibility. */
static inline uint8_t memory_access_read8(struct memory_access* m, uint16_t a) {
#if BEEBJIT_BANK_POINTER_TABLE
  return m->read_regions[a >> 14][a & 0x3fff];
#elif BEEBJIT_BANK_POINTERS
  if (a >= 0x8000 && a < 0xc000)
    return m->p_sideways_read ? m->p_sideways_read[a - 0x8000] : 0;
#endif
  return m->p_mem_read[a];
}
static inline uint16_t memory_access_read16(struct memory_access* m, uint16_t a) {
  return memory_access_read8(m, a) |
         ((uint16_t)memory_access_read8(m, (uint16_t)(a + 1)) << 8);
}

#endif /* BEEBJIT_MEMORY_ACCESS_H */
