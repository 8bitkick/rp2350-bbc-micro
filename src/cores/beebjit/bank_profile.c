#include "bank_profile.h"
#if BEEBJIT_BANK_PROFILE
#include <stdio.h>
#include <inttypes.h>
struct beeb_bank_profile g_beeb_bank_profile;
void beeb_bank_profile_json(char* out, uint32_t size) {
  const struct beeb_bank_profile p = g_beeb_bank_profile;
  snprintf(out,size,",\"beeb_profile\":{\"version\":1,\"time_us\":%" PRIu64
    ",\"switches\":%" PRIu64 ",\"copy_us\":%" PRIu64 ",\"copy_bytes\":%" PRIu64
    ",\"invalidations\":%" PRIu64 ",\"invalidate_us\":%" PRIu64 ",\"invalidate_bytes\":%" PRIu64
    ",\"compiles\":%" PRIu64 ",\"compile_us\":%" PRIu64 ",\"compiled_bytes\":%" PRIu64
    ",\"bank_compiles\":%" PRIu64 "}",os_time_get_us(),p.switches,p.copy_us,p.copy_bytes,
    p.invalidations,p.invalidate_us,p.invalidate_bytes,p.compiles,p.compile_us,p.compiled_bytes,p.bank_compiles);
}
#endif
