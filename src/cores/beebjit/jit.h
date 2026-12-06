#ifndef BEEBJIT_JIT_H
#define BEEBJIT_JIT_H

struct cpu_driver;
struct cpu_driver_funcs;

struct cpu_driver* jit_create(struct cpu_driver_funcs* p_funcs);

#if BEEBJIT_BANK_CACHE
#include <stdint.h>
void jit_bank_report(struct cpu_driver*);
void jit_bank_save(struct cpu_driver*, uint8_t bank, const uint8_t* memory);
void jit_bank_restore(struct cpu_driver*, uint8_t bank, const uint8_t* memory);
#endif
#endif /* BEEJIT_JIT_H */
