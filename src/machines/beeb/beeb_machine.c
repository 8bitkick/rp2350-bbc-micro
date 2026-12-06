#if PRESTO_NULA_DISPLAY_EXPERIMENT
#include "nula/output.h"
#endif

#if NIMBUS_TEST
#include "controller.h"
#endif
/*
 * What the front end asks of the machine, for beebjit: the hooks in
 * machine_if.h and drive.h (the command layer, the USB channel, the web
 * panel and the SD card are common to the machines), the Model B's own USB "!"
 * commands (machine_usb_command) and BBC Micro Bot snapshots (beeb_state.h).
 *
 * All of it runs in the emulator's thread on core 0, in its frame callback or
 * while it waits (presto_machine_frame, presto_machine_poll): inside one of
 * beebjit's timer callbacks, where a disc may be changed (as its own Alt+0
 * does) and a reset requested. Whatever must change the running CPU's view
 * (ROM sockets, a snapshot's memory and registers) waits for that reset and
 * is done in the reset hook, where beebjit's CPU driver resumes from the
 * state it is left.
 *
 * Part of the RP2350 port of beebjit. beebjit is copyright Chris Evans and
 * licensed under the GNU GPL v3; this file is under the same licence.
 */
#include "beeb_main.h"
#include "romfs.h"
#include "os_embedded.h"

#include "adc.h"
#include "bbc.h"
#include "cpu_driver.h"
#include "keyboard.h"
#include "serial_ula.h"
#include "state_6502.h"
#include "via.h"
#include "video.h"

#include "app.h"
#include "drive.h"
#include "sd_persist.h"
#include "disc.h"
#include "disc_drive.h"
#include "frontend.h"
#include "machine_if.h"
#include "board.h"
#include "beeb_state.h"

#include "hardware/watchdog.h"
#include "hardware/clocks.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static struct bbc_struct* s_bbc;
static struct keyboard_struct* s_keyboard;
static uint32_t s_frames;

/* ---- Keys ---- */

void machine_touch_key_begin(int code) {
  if (s_keyboard) keyboard_touch_scan_begin(s_keyboard, code);
}
bool machine_touch_key_scanned(void) {
  return s_keyboard && keyboard_touch_scan_seen(s_keyboard);
}


/* BBC matrix code (row << 4 | column) -> beebjit key (0: none). */
static uint8_t s_matrix_keys[0x80];

static void
keys_init(void) {
  uint32_t key;
  for (key = 1; key < k_keyboard_key_SPECIAL_release_all; ++key) {
    int32_t row;
    int32_t col;
    keyboard_bbc_key_to_rowcol((uint8_t) key, &row, &col);
    if ((row >= 0) && (row < 8) && (col >= 0) && (col < 16) &&
        (s_matrix_keys[(row << 4) | col] == 0)) {
      s_matrix_keys[(row << 4) | col] = (uint8_t) key;
    }
  }
}

static void
key_event(uint8_t key, bool down) {
  if ((s_keyboard == NULL) || (key == 0)) {
    return;
  }
  if (down) {
    keyboard_system_key_pressed(s_keyboard, key);
  } else {
    keyboard_system_key_released(s_keyboard, key);
  }
}

const char*
machine_name(void) {
  return "beeb";
}

void
MACHINE_KEY_IMPL(int vkey, bool down) {
  if ((vkey >= 0) && (vkey < 0x80)) {
    key_event(s_matrix_keys[vkey], down);
  }
}

/* The USB channel's keys: SDL scancodes, as tools/presto.py sends them. */
static uint8_t sdl_key(uint32_t sc);

void
machine_key_sdl(uint32_t sc, bool down) {
#if NIMBUS_TEST
  uint8_t key=sdl_key(sc);
  for(int i=0;i<128;i++)if(key && s_matrix_keys[i]==key){machine_key(i,down);return;}
#else
  key_event(sdl_key(sc), down);
#endif
}

static uint8_t
sdl_key(uint32_t sc) {
  static const uint8_t k_keys[] = {
    [40] = k_keyboard_key_enter, [41] = k_keyboard_key_escape,
    [42] = k_keyboard_key_backspace, [43] = k_keyboard_key_tab, [44] = ' ',
    [45] = '-', [46] = '=', [47] = '[', [48] = ']', [49] = '\\',
    [51] = ';', [52] = '\'', [53] = '`', [54] = ',', [55] = '.', [56] = '/',
    [57] = k_keyboard_key_caps_lock, [67] = k_keyboard_key_f0,
    [69] = k_keyboard_key_f12, [77] = k_keyboard_key_end,
    [79] = k_keyboard_key_arrow_right, [80] = k_keyboard_key_arrow_left,
    [81] = k_keyboard_key_arrow_down, [82] = k_keyboard_key_arrow_up,
  };
  if ((sc >= 4) && (sc <= 29)) {
    return (uint8_t) ('A' + (sc - 4));
  }
  if ((sc >= 30) && (sc <= 38)) {
    return (uint8_t) ('1' + (sc - 30));
  }
  if (sc == 39) {
    return '0';
  }
  if ((sc >= 58) && (sc <= 66)) {
    return (uint8_t) (k_keyboard_key_f1 + (sc - 58));
  }
  if ((sc == 224) || (sc == 228)) {
    return k_keyboard_key_ctrl;
  }
  if (sc == 225) {
    return k_keyboard_key_shift_left;
  }
  if (sc == 229) {
    return k_keyboard_key_shift_right;
  }
  if (sc < sizeof(k_keys)) {
    return k_keys[sc];
  }
  return 0;
}

void
machine_break(void) {
  if (s_bbc != NULL) {
    bbc_request_reset(s_bbc, 0);
  }
}

/* SHIFT held for a second after a reset, as SHIFT+BREAK: the disc boots.
 * (A power-on reset clears the keyboard, so the reset hook presses it again.)
 */
enum {
  k_boot_shift_frames = 50,
};
static uint32_t s_boot_shift_frames;

void
machine_boot_shift(void) {
  s_boot_shift_frames = k_boot_shift_frames;
  key_event(k_keyboard_key_shift_left, true);
}

static void
boot_shift_cancel(void) {
  if (s_boot_shift_frames != 0) {
    s_boot_shift_frames = 0;
    key_event(k_keyboard_key_shift_left, false);
  }
}

/* ---- The keyboard's LEDs ---- */

unsigned
machine_leds(void) {
  uint8_t ic32;
  unsigned leds = 0;
  if (s_bbc == NULL) {
    return 0;
  }
  /* CAPS LOCK and SHIFT LOCK are lit when their IC32 latch bits are low. */
  ic32 = bbc_get_IC32(s_bbc);
  if (!(ic32 & 0x40)) {
    leds |= 1;
  }
  if (!(ic32 & 0x80)) {
    leds |= 2;
  }
  if (serial_ula_is_motor_on(bbc_get_serial_ula(s_bbc))) {
    leds |= 4;
  }
  return leds;
}

/* ---- ROM sockets ----
 * BASIC 15 and DFS 14, as built in, but a snapshot may want its own layout
 * (below, under snapshots): the banks are swapped
 * between sockets, so a change costs no memory. The Graphics Extension ROM,
 * if the build has one, is loaded into its socket only when wanted.
 */
enum {
  k_rom_basic,
  k_rom_dfs,
  k_rom_count,
};
static int8_t s_rom_socket[k_rom_count] = { 15, 14 };
static int8_t s_gxr_socket = -1;
/* Wanted at the next power-on reset. */
static int8_t s_want_socket[k_rom_count] = { 15, 14 };
static int8_t s_want_gxr = -1;

#define GXR_ROM_NAME "roms/gxr.rom"

static void
rom_move(int rom, int to) {
  int from = s_rom_socket[rom];
  int i;
  if (from == to) {
    return;
  }
  bbc_swap_roms(s_bbc, (uint8_t) from, (uint8_t) to);
  for (i = 0; i < k_rom_count; ++i) {
    if (s_rom_socket[i] == to) {
      s_rom_socket[i] = (int8_t) from;
    }
  }
  if (s_gxr_socket == to) {
    s_gxr_socket = (int8_t) from;
  }
  s_rom_socket[rom] = (int8_t) to;
}

static void
gxr_set(int socket) {
  static uint8_t* s_p_zeros;
  const struct romfs_file* p_gxr = romfs_find_builtin(GXR_ROM_NAME);
  if ((p_gxr == NULL) || (socket == s_gxr_socket)) {
    return;
  }
  if (s_gxr_socket >= 0) {
    if (s_p_zeros == NULL) {
      s_p_zeros = beebjit_embedded_malloc_big(16384);
      (void) memset(s_p_zeros, '\0', 16384);
    }
    bbc_load_rom(s_bbc, (uint8_t) s_gxr_socket, s_p_zeros);
    s_gxr_socket = -1;
  }
  if (socket >= 0) {
    bbc_load_rom(s_bbc, (uint8_t) socket, (uint8_t*) p_gxr->p_data);
    s_gxr_socket = (int8_t) socket;
  }
}

static void
roms_apply(void) {
  int i;
  for (i = 0; i < k_rom_count; ++i) {
    rom_move(i, s_want_socket[i]);
  }
  gxr_set(s_want_gxr);
}

void
presto_rom_layout_default(void) {
  s_want_socket[k_rom_basic] = 15;
  s_want_socket[k_rom_dfs] = 14;
  s_want_gxr = -1;
}

/* ---- Drive 0 (src/common/drive.c decides what goes in it) ----
 * beebjit reads the disc from a file in RAM, the drive's own copy (PSRAM): it
 * takes a copy of its own as the disc goes in (building tracks from it as the
 * drive reaches them), and, the disc being writeable and mutable, writes each
 * track the drive has written back into the file once the head has gone
 * round (disc_flush_writes). So the file is the disc as written, and the save
 * disc reads its sectors from there.
 */
static uint8_t* s_drive;           /* DRIVE_IMAGE_MAX bytes */
static uint32_t s_drive_size;

static void
reset_to_boot(void) {
  presto_rom_layout_default();   /* after a snapshot: our own sockets */
  machine_boot_shift();
  bbc_request_reset(s_bbc, 1);
}

void
machine_drive_load(const uint8_t* p_image, uint32_t size, bool dsd, bool boot) {
  const char* p_file = (dsd ? "drive0.dsd" : "drive0.ssd");
  if ((s_bbc == NULL) || (s_drive == NULL)) {
    return;
  }
  /* The disc in the drive out first (its last writes go to the old image). */
  bbc_replace_disc(s_bbc, NULL, 0, 0);
  s_drive_size = 0;
  if ((p_image != NULL) && (size != 0) && (size <= DRIVE_IMAGE_MAX)) {
    /* The whole disc, 80 tracks a side: an image holds only the sectors up
     * to its last file, and writes may go beyond.
     */
    uint32_t whole = ((dsd ? 2u : 1u) * 80 * 10 * 256);
    if (p_image != s_drive) {
      (void) memcpy(s_drive, p_image, size);
    }
    if (size < whole) {
      (void) memset((s_drive + size), '\0', (whole - size));
      size = whole;
    }
    s_drive_size = size;
    romfs_set_ram_file_writeable(p_file, s_drive, size);
    bbc_replace_disc(s_bbc, p_file, 0, 1);
  }
  if (boot) {
    reset_to_boot();
  }
}

uint32_t
machine_drive_writes(void) {
  return romfs_ram_writes();
}

bool
machine_drive_sector(int track, int sector, uint8_t* p_out) {
  uint32_t at = ((((uint32_t) track * 10) + (uint32_t) sector) * 256);
  if ((at + 256) > s_drive_size) {
    return false;
  }
  /* The file is the disc as written: hand back every sector (the save disc
   * rewrites only the flash sectors that differ).
   */
  (void) memcpy(p_out, (s_drive + at), 256);
  return true;
}

// The Model B writes decoded SSD sectors into its RAM-backed file. Unlike
// Master, export every sector; the shared SD writer verifies the source image.
int
machine_sd_sector(int track, int sector, uint8_t* out) {
  if (s_drive == NULL || track < 0 || track >= 80 || sector < 0 || sector >= 10)
    return -1;
  return machine_drive_sector(track, sector, out) ? 1 : -1;
}

void
machine_sd_flush(void) {
  if (s_bbc == NULL) return;
  struct disc_struct* disc = disc_drive_get_disc(bbc_get_drive_0(s_bbc));
  if (disc != NULL) disc_flush_writes(disc);
}

void
machine_drive_clean(void) {
}

/* ---- BBC Micro Bot snapshots ----
 * The format is tools/presto.py's (it packs the snapshot). The lessons,
 * from the BBC Micro Bot's own restore: our ROMs move to the snapshot's sockets, the
 * machine resets (without booting) and runs for a moment so the OS sets up
 * the hardware, then a BREAK, and in its reset hook the snapshot's memory,
 * VIA timers, paged ROM, screen size, CRTC, ULA and registers go in.
 */
#define STATE_RAM 0x8000
#define VIA_BYTES 22
#define STATE_BYTES (STATE_RAM + 18 + 1 + 16 + 7 + 5 + (2 * VIA_BYTES))
#define RESET_FRAMES 60

enum {
  k_state_idle,
  k_state_received,
  k_state_resetting,
  k_state_applying,
};
static uint8_t s_state_stage;
static uint32_t s_state_frames;

static uint8_t*
state_buf(void) {
  uint8_t* p_ram = presto_beebjit_disc_ram();
  return (p_ram == NULL) ? NULL : (p_ram + DRIVE_IMAGE_MAX);
}

void
presto_state_receive(const char* p_args) {
  unsigned long size = strtoul(p_args, NULL, 10);
  uint8_t* p_buf = state_buf();
  uint32_t n;
  if (p_buf == NULL) {
    (void) printf("STATE error: no PSRAM\n");
    return;
  }
  if (size != STATE_BYTES) {
    (void) printf("STATE error: expected %u bytes\n", (unsigned) STATE_BYTES);
    return;
  }
  (void) printf("STATE ready\n");
  (void) fflush(stdout);
  for (n = 0; n < size; ++n) {
    int c = getchar_timeout_us(2000000);
    if (c == PICO_ERROR_TIMEOUT) {
      (void) printf("STATE error: timed out after %lu bytes\n",
                    (unsigned long) n);
      return;
    }
    p_buf[n] = (uint8_t) c;
    if ((n & 0xFF) == 0) {
      watchdog_update();
    }
  }
  s_state_stage = k_state_received;
  (void) printf("STATE ok\n");
}

static uint32_t
get32(const uint8_t* p) {
  return (p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24));
}

/* Timers and interrupts; never the ports. jsbeeb keeps the
 * latches in 2MHz ticks: beebjit wants them in 1MHz (as its state.c).
 */
static void
restore_via(struct via_struct* p_via, const uint8_t* p, int irq) {
  uint8_t ORA, ORB, DDRA, DDRB, SR, ACR, PCR, IFR, IER, pa, pb;
  uint8_t t1_fired, t2_fired, t1_pb7;
  int32_t t1c, t1l, t2c, t2l;
  via_get_registers(p_via, &ORA, &ORB, &DDRA, &DDRB, &SR, &ACR, &PCR, &IFR,
                    &IER, &pa, &pb, &t1c, &t1l, &t2c, &t2l, &t1_fired,
                    &t2_fired, &t1_pb7);
  via_set_registers(p_via, ORA, ORB, DDRA, DDRB, SR, p[18], p[19],
                    (p[20] & 0x7F), (p[21] & 0x7F), pa, pb,
                    (int32_t) get32(p), ((int32_t) get32(p + 4) >> 1),
                    (int32_t) get32(p + 8), ((int32_t) get32(p + 12) >> 1),
                    p[16], p[17], t1_pb7);
  state_6502_set_irq_level(bbc_get_6502(s_bbc),
                           irq,
                           ((p[20] & p[21] & 0x7F) != 0));
}

static void
state_apply(void) {
  static const uint8_t k_size_for_mode[8] = { 1, 1, 1, 0, 3, 3, 2, 2 };
  uint8_t* p_s = state_buf();
  const uint8_t* p_crtc = (p_s + STATE_RAM);
  const uint8_t* p_ula = (p_crtc + 18);
  const uint8_t* p_pal = (p_ula + 1);
  const uint8_t* p_cpu = (p_pal + 16);
  const uint8_t* p_extra = (p_cpu + 7);
  const uint8_t* p_vias = (p_extra + 5);
  uint8_t paged = p_extra[1];
  uint8_t crtc_reg = p_extra[2];
  uint8_t ic32 = p_extra[3];
  uint8_t flags = p_extra[4];
  struct video_struct* p_video = bbc_get_video(s_bbc);
  uint8_t palette[16];
  uint32_t i;

  bbc_set_memory_block(s_bbc, 0, STATE_RAM, p_s);

  /* VIAs first, before anything else touches the machine. */
  if (flags & 4) {
    restore_via(bbc_get_sysvia(s_bbc), p_vias, k_state_6502_irq_via_1);
  }
  if (flags & 8) {
    restore_via(bbc_get_uservia(s_bbc), (p_vias + VIA_BYTES),
                k_state_6502_irq_via_2);
  }

  bbc_sideways_select(s_bbc, (paged & 15));

  /* The screen's wrap-around size: the system VIA's latch. */
  if (!(flags & 1)) {
    uint8_t size = k_size_for_mode[p_s[0x355] & 7];
    ic32 = (uint8_t) ((bbc_get_IC32(s_bbc) & ~0x30) |
                      ((size & 2) ? 0x10 : 0) |
                      ((size & 1) ? 0x20 : 0));
  }
  bbc_set_IC32(s_bbc, ic32);

  for (i = 0; i < 17; ++i) {
    video_crtc_write(p_video, 0, (uint8_t) i);
    video_crtc_write(p_video, 1, p_crtc[i]);
  }
  if (flags & 2) {
    video_crtc_write(p_video, 0, crtc_reg);
  }
  video_set_ula_control(p_video, p_ula[0]);
  /* Saved as the colours: the ULA takes their low 3 bits inverted. */
  for (i = 0; i < 16; ++i) {
    palette[i] = (uint8_t) ((~p_pal[i] & 7) | (p_pal[i] & 8));
  }
  video_set_ula_full_palette(p_video, palette);

  state_6502_set_registers(bbc_get_6502(s_bbc),
                           p_cpu[0],
                           p_cpu[1],
                           p_cpu[2],
                           p_cpu[3],
                           (p_cpu[4] | 0x20),
                           (uint16_t) (p_cpu[5] | (p_cpu[6] << 8)));
}

void
presto_state_apply_pending(void) {
  if (s_state_stage == k_state_received) {
    const uint8_t* p_s = state_buf();
    uint8_t layout = p_s[STATE_RAM + 18 + 1 + 16 + 7];
    int gxr = ((layout == 1) ? 7 : 13);
    s_want_socket[k_rom_basic] = ((layout == 1) ? 12 : 15);
    s_want_socket[k_rom_dfs] = ((layout == 1) ? 13 : 14);
    /* GXR if the OS's ROM table in the snapshot shows one in its socket. */
    s_want_gxr = (int8_t) ((p_s[0x2A1 + gxr] != 0) ? gxr : -1);
    boot_shift_cancel();
    bbc_request_reset(s_bbc, 1);
    s_state_frames = RESET_FRAMES;
    s_state_stage = k_state_resetting;
  } else if ((s_state_stage == k_state_resetting) && !--s_state_frames) {
    s_state_stage = k_state_applying;
    bbc_request_reset(s_bbc, 0);
  }
}

/* ---- The reset hook ---- */

/* ---- The app run alongside the machine (src/common/app_api.h) ---- */

static struct machine_hook_io s_app_io;

static void
app_key(int row, int col, bool down) {
  machine_key(((row & 7) << 4) | (col & 15), down);
}

static void
app_analogue(int channel, uint16_t value) {
  adc_set_channel_value(bbc_get_adc(s_bbc), (uint32_t) (channel & 3), value);
}

static void
app_frame_beeb(void) {
  struct machine_hook_io* p_io = &s_app_io;
  if (p_io->version == 0) {
    /* The Model B: 32 KB of RAM at &0000 (the flat memory's bottom half); no
     * shadow RAM, ANDY or HAZEL.
     */
    p_io->version = MACHINE_HOOK_VERSION;
    p_io->model = MACHINE_MODEL_BBC_B;
    p_io->mos = 120;
    p_io->ram = bbc_get_mem_read(s_bbc);
    p_io->ram_size = 0x8000;
    p_io->key = app_key;
    p_io->analogue = app_analogue;
  }
  app_frame(p_io);
}

static void
reset_hook(void* p, uint32_t flags) {
#if PRESTO_NULA_DISPLAY_EXPERIMENT
  beeb_nula_reset();
#endif
  (void) p;
  s_app_io.resets++;
#if NIMBUS_TEST
  controller_reset();
#endif
  if (flags & k_cpu_flag_hard_reset) {
    roms_apply();
    if (s_boot_shift_frames != 0) {
      key_event(k_keyboard_key_shift_left, true);
    }
  }
  if ((flags & k_cpu_flag_soft_reset) &&
      (s_state_stage == k_state_applying)) {
    state_apply();
    s_state_stage = k_state_idle;
  }
}

/* ---- The Model B's own USB commands (the rest are common: frontend.c) ----
 *   !crtc                      the CRTC registers
 *   !state <size>              load a BBC Micro Bot snapshot
 *   !peek <hex addr> [len], !mem, !psram, !clk, !lcd
 *   !lock [lead us]            the frame lock's phase error (beeb_main.c)
 *   !prof, !profdump           (PRESTO_BEEBJIT_PROF) sample core 0 again,
 *                              fetch the samples (tools/prof.py)
 */
bool
machine_usb_command(const char* p_cmd) {
  if (0) {
#if PRESTO_BEEBJIT_PROF
  } else if (!strncmp(p_cmd, "prof", 4) &&
             ((p_cmd[4] == '\0') || (p_cmd[4] == ' '))) {
    presto_prof_restart();
  } else if (!strcmp(p_cmd, "profdump")) {
    presto_prof_dump();
#endif
  } else if (!strcmp(p_cmd, "crtc")) {
    uint8_t regs[18];
    int i;
    video_get_crtc_registers(bbc_get_video(s_bbc), regs);
    (void) printf("CRTC");
    for (i = 0; i < 18; ++i) {
      (void) printf(" R%d=%d", i, regs[i]);
    }
    (void) printf("\n");
  } else if (!strncmp(p_cmd, "state ", 6)) {
    presto_state_receive(p_cmd + 6);
  } else if (!strncmp(p_cmd, "peek ", 5)) {
    const uint8_t* p_mem = bbc_get_mem_read(s_bbc);
    unsigned addr = 0;
    unsigned len = 16;
    unsigned i;
    (void) sscanf(p_cmd + 5, "%x %u", &addr, &len);
    (void) printf("PEEK %04x", addr);
    for (i = 0; (i < len) && ((addr + i) < 0x10000); ++i) {
      (void) printf(" %02x", p_mem[addr + i]);
    }
    (void) printf("\n");
  } else if (!strcmp(p_cmd, "mem")) {
    extern char __StackLimit;
    struct mallinfo m = mallinfo();
    size_t big_used;
    size_t big_peak;
    size_t small_total;
    beebjit_embedded_get_alloc_stats(&big_used, &big_peak, &small_total);
    (void) printf("MEM heap used=%u free_in_heap=%u unclaimed=%u psram_used=%u\n",
                  (unsigned) m.uordblks, (unsigned) m.fordblks,
                  (unsigned) (&__StackLimit - (char*) sbrk(0)),
                  (unsigned) big_used);
    presto_beebjit_print_stacks();
  } else if (!strncmp(p_cmd, "lock", 4) &&
             ((p_cmd[4] == '\0') || (p_cmd[4] == ' '))) {
    presto_beebjit_lock(p_cmd + ((p_cmd[4] == ' ') ? 5 : 4));
  } else if (!strcmp(p_cmd, "psram")) {
    (void) printf("PSRAM %u bytes\n", (unsigned) board_psram_size());
  } else if (!strcmp(p_cmd, "clk")) {
    /* Measured by the clocks block's frequency counter, against the crystal. */
    (void) printf("CLK sys=%lu kHz (measured), %lu kHz (set)\n",
                  (unsigned long) frequency_count_khz(
                      CLOCKS_FC0_SRC_VALUE_CLK_SYS),
                  (unsigned long) (clock_get_hz(clk_sys) / 1000));
  } else if (!strcmp(p_cmd, "lcd")) {
    board_display_debug();
  } else {
    return false;
  }
  return true;
}

/* ---- ---- */

void
presto_machine_init(struct bbc_struct* p_bbc, const char* p_builtin_disc) {
  s_bbc = p_bbc;
  s_keyboard = bbc_get_keyboard(p_bbc);
  keys_init();
  bbc_set_host_reset_callback(p_bbc, reset_hook, NULL);
  /* Drive 0: the built-in disc (or its save disc), from a copy in PSRAM. */
  s_drive = beebjit_embedded_malloc_big(DRIVE_IMAGE_MAX);
  {
    const struct romfs_file* p_builtin =
        (p_builtin_disc != NULL) ? romfs_find_builtin(p_builtin_disc) : NULL;
    const uint8_t* p_disc = (p_builtin != NULL) ? p_builtin->p_data : NULL;
    uint32_t disc_size = (p_builtin != NULL) ? p_builtin->size : 0;
    /* The app (app.c): checked; its disc, if it carries one, the built-in disc. */
    app_load(MACHINE_MODEL_BBC_B, &p_disc, &disc_size);
    drive0_init(p_disc, disc_size, presto_beebjit_disc_ram());
  }
  frontend_init();
}

void
presto_machine_frame(void) {
  s_frames++;
  /* beebjit's own autoboot boots the built-in disc at power on; after
   * that, resets boot only when asked (machine_boot_shift), as a Model B's
   * keyboard links have it.
   */
  if (s_frames == 200) {
    bbc_set_autoboot(s_bbc, 0);
  }
  if ((s_boot_shift_frames != 0) && (--s_boot_shift_frames == 0)) {
    key_event(k_keyboard_key_shift_left, false);
  }
  presto_state_apply_pending();
  frontend_frame();
  app_frame_beeb();
}

void
presto_machine_poll(void) {
  frontend_poll();
}

#if NIMBUS_TEST
void machine_controller(unsigned port,uint16_t x,uint16_t y,unsigned directions,bool fire) {
    (void)directions;if(!s_bbc||port<1||port>2)return;
    adc_set_channel_value(bbc_get_adc(s_bbc),(port-1)*2,x);
    adc_set_channel_value(bbc_get_adc(s_bbc),(port-1)*2+1,y);
    unsigned mask=1u<<(port+3);
    via_update_peripheral_b(bbc_get_sysvia(s_bbc),mask,fire?0:mask);
}
#endif
