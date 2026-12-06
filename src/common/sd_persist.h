#ifndef SD_PERSIST_H
#define SD_PERSIST_H
#include <stdbool.h>
#include <stdint.h>
#if MACHINE_MASTER || MACHINE_BEEB
void sd_persist_attach(const char *, const uint8_t *, uint32_t);
void sd_persist_detach(void);
void sd_persist_frame(void);
bool sd_persist_sync(void);
void sd_persist_json(char *, uint32_t);
// Export a sector: -1 invalid/unreadable, 0 unchanged, 1 copied.
#if MACHINE_BEEB
void machine_sd_flush(void);
#else
static inline void machine_sd_flush(void) {}
#endif
int machine_sd_sector(int track, int sector, uint8_t *out);
bool board_sd_checkpoint(const char *name, uint32_t old_size, uint32_t old_hash,
                         uint32_t size, uint32_t *new_hash);
#else
static inline void sd_persist_attach(const char *n,const uint8_t *p,uint32_t z){(void)n;(void)p;(void)z;}
static inline void sd_persist_detach(void){}
static inline void sd_persist_frame(void){}
static inline bool sd_persist_sync(void){return true;}
static inline void sd_persist_json(char *p,uint32_t n){if(n)*p=0;}
#endif
#endif
