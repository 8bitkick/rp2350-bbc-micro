#ifndef BEEB_NULA_DIAGNOSTICS_H
#define BEEB_NULA_DIAGNOSTICS_H
#include <stdint.h>
#if PRESTO_NULA_RUNTIME_DIAG
void beeb_nula_diag_init(void);
void beeb_nula_diag_stage(uint32_t stage,uint32_t detail);
void beeb_nula_diag_fault(uint32_t pc,uint32_t cfsr,uint32_t bfar);
void beeb_nula_diag_panic(uint32_t text,uint32_t lr);
void beeb_nula_diag_json(char*,uint32_t);
#else
static inline void beeb_nula_diag_init(void){}
static inline void beeb_nula_diag_stage(uint32_t s,uint32_t d){(void)s;(void)d;}
#endif
#endif
