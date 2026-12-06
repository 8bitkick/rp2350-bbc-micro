#ifndef BEEBJIT_BANK_PROFILE_H
#define BEEBJIT_BANK_PROFILE_H
#if BEEBJIT_BANK_PROFILE
#include <stdint.h>
#include "os_time.h"
struct beeb_bank_profile {
  uint64_t switches, copy_us, copy_bytes;
  uint64_t invalidations, invalidate_us, invalidate_bytes;
  uint64_t compiles, compile_us, compiled_bytes, bank_compiles;
};
extern struct beeb_bank_profile g_beeb_bank_profile;
void beeb_bank_profile_json(char* out, uint32_t size);
#endif
#endif
