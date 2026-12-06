/*
 * ST7701 480x480 RGB panel driver for the Pimoroni Presto.
 *
 * Adapted from Pimoroni's MIT licensed driver (pimoroni/presto drivers/st7701),
 * Copyright (c) 2024 Pimoroni Ltd. Stripped down to RGB565 and given a per-row
 * source mapping so that a short framebuffer can be stretched vertically for free.
 */
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#if PRESTO_NULA_DISPLAY_EXPERIMENT
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#endif
#include "board.h"
#include "presto_nula_display.h"

#ifndef PRESTO_LCD_TIMING_DMA
#define PRESTO_LCD_TIMING_DMA 1
#endif

#include "st7701_parallel.pio.h"
#include "st7701_timing.pio.h"
#if PRESTO_NULA_DISPLAY_EXPERIMENT
#if !MACHINE_BEEB || !PRESTO_LCD_TIMING_DMA
#error NuLA display switching requires BBC and timing DMA
#endif
#include "st7701_nula_rgb565.pio.h"
_Static_assert(sizeof(st7701_nula_rgb565_program_instructions)<=sizeof(st7701_rgbe_program_instructions), "RGB program must fit reserved classic instruction space");
static bool nula_rgb565, nula_switch_pending, nula_switch_rgb565;
static uint display_owner_core;
static bool display_initialized;
#define DISPLAY_ROW_WORDS (nula_rgb565 ? (BOARD_DISPLAY_WIDTH/2+1) : BOARD_DISPLAY_ROW_WORDS)
#define DISPLAY_ROW_START (nula_rgb565 ? st7701_nula_rgb565_offset_row_start : st7701_rgbe_offset_row_start)
#else
#define DISPLAY_ROW_WORDS BOARD_DISPLAY_ROW_WORDS
#define DISPLAY_ROW_START st7701_rgbe_offset_row_start
#endif

#define LCD_SPI         spi1
#define LCD_CS          28
#define LCD_CLK         26
#define LCD_DAT         27
#define LCD_BACKLIGHT   45
#define LCD_D0          1
#define LCD_HSYNC       19
#define LCD_VSYNC       20
#define LCD_DE          21
#define LCD_DOT_CLK     22

#define BACKLIGHT_PWM_TOP 6200

// The vertical front porch sets the refresh rate: PRESTO_LCD_V_FRONT_PORCH lines of 530 dot
// clocks at 15.625 MHz (clk_sys 250 MHz / 16). 5 lines gave 59.2 Hz; 96 give 50.05 Hz, the
// BBC's frame rate (312 lines of 64 us: 50.08 Hz), so an emulator locked to the frame
// interrupt (board_display_frame_time_us) shows each of its frames once, whole.
#ifndef PRESTO_LCD_V_FRONT_PORCH
#define PRESTO_LCD_V_FRONT_PORCH 96
#endif
#define TIMING_V_PULSE   8
#define TIMING_V_BACK    (5 + TIMING_V_PULSE)
#define TIMING_V_DISPLAY (BOARD_DISPLAY_HEIGHT + TIMING_V_BACK)
#define TIMING_V_FRONT   (PRESTO_LCD_V_FRONT_PORCH + TIMING_V_DISPLAY)
#define TIMING_H_FRONT   4
#define TIMING_H_PULSE   16
#define TIMING_H_BACK    30
#define TIMING_H_DISPLAY BOARD_DISPLAY_WIDTH
#ifndef TIMING_H_DATA_LEAD
#define TIMING_H_DATA_LEAD 1    // dots the data SM's irq leads the panel's first pixel
#endif

// The pixel programs have PIO1's 32 instructions to themselves; the timing program (which also
// clocks the panel) runs in PIO2 and raises PIO1's IRQ flags with "prev" index mode
static PIO lcd_pio = pio1;
static PIO timing_pio = pio2;
#define IRQ_PREV 0x08u   // irq instruction index mode 01: the next lower numbered PIO block
static uint parallel_sm, timing_sm;
static bool rgbe_ok;    // false if the pixel program couldn't be loaded (see !lcd)
static uint lcd_dma, lcd_dma2;

// The DMA walks the row table itself, one address per line, so there is no interrupt per line at
// all, only one per frame to rewind it. The table ends with a NULL, and a zero written to a DMA
// trigger register doesn't start the channel.
static const uint16_t *const *volatile row_table;
static const uint16_t *const *pending_rows;
static volatile uint32_t frame_count;
static volatile uint32_t frame_time_us;     // when the current frame's display area began
static uint32_t display_offset_us;          // from the frame interrupt (the front porch's start) to it
static uint32_t line_ns;                    // a line's time

// the timing SM's instruction word for one quarter (front porch, sync, back porch, display)
// of one line; see st7701_timing.pio
static uint32_t __not_in_flash_func(timing_word)(uint row, uint phase) {
    uint32_t instr;
    switch (phase) {
        case 0:
            instr = 0x4000B042u;  // HSYNC high, NOP
            instr |= (TIMING_H_FRONT - 3) << 16;
            break;
        case 1:
            instr = 0x0000B042u;  // HSYNC low, NOP
            instr |= (TIMING_H_PULSE - 3) << 16;
            break;
        case 2:
            instr = 0x40000000u;  // HSYNC high
            if (row >= TIMING_V_BACK && row < TIMING_V_DISPLAY) instr |= 0xD004u | IRQ_PREV;  // irq 4 -> data SM
            else instr |= 0xB042u;
            // the data SM's first pixel reaches the pins a dot after its irq: raise it a dot early,
            // so pixel 0 is the panel's first (the panel, in HV mode, starts 0x2E dots after HSYNC)
            instr |= (TIMING_H_BACK - 3 - TIMING_H_DATA_LEAD) << 16;
            break;
        default:
            instr = 0x40000000u;  // HSYNC high
            if (row == TIMING_V_DISPLAY) instr |= 0xD001u | IRQ_PREV;  // irq 1 -> new frame
            else if (row >= TIMING_V_BACK - 1 && row < TIMING_V_DISPLAY) instr |= 0xD000u | IRQ_PREV;  // irq 0 -> new line
            else instr |= 0xB042u;
            instr |= (TIMING_H_DISPLAY - 3 + TIMING_H_DATA_LEAD) << 16;
            break;
    }
    if (row >= TIMING_V_PULSE) instr |= 0x80000000u;  // VSYNC high outside the pulse
    return instr;
}

#if PRESTO_LCD_TIMING_DMA
// The timing words repeat every frame, so rather than an ISR refilling the timing SM, a DMA
// channel streams this table into it and a second channel restarts it at the end of each frame
static uint32_t timing_table[TIMING_V_FRONT * 4];
static const uint32_t *timing_table_addr = timing_table;
static uint timing_dma, timing_dma2, timing_offset;
#else
static uint16_t timing_row, timing_phase;

static void __not_in_flash_func(timing_isr)(void) {
    while (!pio_sm_is_tx_fifo_full(timing_pio, timing_sm)) {
        pio_sm_put(timing_pio, timing_sm, timing_word(timing_row, timing_phase));
        if (++timing_phase == 4) {
            timing_phase = 0;
            if (++timing_row >= TIMING_V_FRONT) timing_row = 0;
        }
    }
}
#endif

// The pixel program's colour registers (see st7701_parallel.pio): red, green and blue as the pins
// take them (RGB565, bit reversed onto GP1-16); their complements are cyan, magenta and yellow.
// Loaded at each frame start, after the restart that clears them.
static uint32_t pins_for(uint16_t rgb565) {
    uint32_t r;
    __asm ("rbit %0, %1" : "=r" (r) : "r" ((uint32_t) rgb565 << 16));  // bit reversed onto the pins
    return r;
}

// An instruction written to the state machine runs on its next clock, and it runs at a quarter
// or so of the system clock: write the next one sooner and it replaces this one unrun
static void __not_in_flash_func(sm_exec)(uint instr) {
    pio_sm_exec(lcd_pio, parallel_sm, instr);
    busy_wait_at_least_cycles(32);
}

static void __not_in_flash_func(load_colours)(void) {
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    if (nula_rgb565) {
        pio_sm_put(lcd_pio, parallel_sm, BOARD_DISPLAY_WIDTH - 1);
        sm_exec(pio_encode_pull(false, true));
        sm_exec(pio_encode_mov(pio_y, pio_osr));
        sm_exec(pio_encode_out(pio_null, 32));
        return;
    }
#endif
    static const uint8_t to[3] = {pio_x, pio_y, pio_isr};
    static const uint16_t rgb[3] = {0xf800, 0x07e0, 0x001f};
    for (int i = 0; i < 3; i++) {
        pio_sm_put(lcd_pio, parallel_sm, pins_for(rgb[i]));
        sm_exec(pio_encode_pull(false, true));
        sm_exec(pio_encode_mov((enum pio_src_dest) to[i], pio_osr));
        // empty the OSR: with autopull on, a pull does nothing while it's full, so without this
        // every register got the first colour
        sm_exec(pio_encode_out(pio_null, 32));
    }
}

// What the frame interrupt saw (STATS): the most it ran late; the frames whose rows it found out of
// step, and restarted (the picture rolled); the frames it never ran for at all (core 0 busy with
// interrupts off: a flash write); and those it ran too late in to check
static uint32_t late_max_us, late_frames, missed_frames, resyncs, last_isr_us, period_us;

#if PRESTO_LCD_TIMING_DMA
// Each frame's rows are started by DMA, not by the CPU: when the timing table comes round again
// (the end of the front porch, a dozen lines before the display area), timing_dma2 chains to
// frame_dma, which points lcd_dma2 back at the row table's second entry, then to frame_dma2, which
// loads the first row into lcd_dma and starts it. So the panel keeps its picture through anything
// that stops the cores, a flash write among them (it used to roll: this interrupt restarted the
// rows, and a flash write held it off past the start of the picture).
static uint frame_dma, frame_dma2;
static const uint16_t *const *volatile row_table_1;    // &row_table[1], for frame_dma
#endif

#if PRESTO_NULA_DISPLAY_EXPERIMENT
static spin_lock_t *nula_cache_lock;
uint32_t __not_in_flash_func(board_nula_cache_lock)(void){return spin_lock_blocking(nula_cache_lock);}
void __not_in_flash_func(board_nula_cache_unlock)(uint32_t irq){spin_unlock(nula_cache_lock,irq);}
void board_display_nula_reader(int (*reader)(unsigned,void*));
#endif

#if PRESTO_NULA_DISPLAY_EXPERIMENT
/* PSRAM is read by the CPU ahead of scanout; display DMA sees only SRAM.
 * The 256 source rows stretch to 480 LCD rows. Repeated LCD rows share a
 * buffered source row, so each source row is copied once, not once per LCD
 * line. Retire it only after its LAST LCD use completes. A late refill skips
 * endangered slots and resumes ahead of scanout rather than stopping a frame.
 * IRQ2 is separate from the audio IRQ1. */
#define NULA_SOURCE_ROWS 256
static inline unsigned nula_source_row(unsigned lcd_row) {
    return lcd_row*NULA_SOURCE_ROWS/BOARD_DISPLAY_HEIGHT;
}
static inline unsigned nula_first_lcd_row(unsigned source_row) {
    return (source_row*BOARD_DISPLAY_HEIGHT+NULA_SOURCE_ROWS-1)/NULA_SOURCE_ROWS;
}
#define NULA_SCAN_ROWS 8
#define NULA_SCAN_WORDS (BOARD_DISPLAY_WIDTH / 2 + 1)
static uint32_t nula_scan_pixels[NULA_SCAN_ROWS][NULA_SCAN_WORDS];
static uint32_t nula_copy_row[NULA_SCAN_WORDS];
static const uint16_t *nula_scan_rows[BOARD_DISPLAY_HEIGHT + 1];
static const uint16_t *const *nula_source_rows;
static int nula_completed = -1;
static int (*nula_reader)(unsigned,void*);
void board_display_nula_reader(int (*reader)(unsigned,void*)){nula_reader=reader;}
static uint32_t nula_packed_reads,nula_rgb_reads;
static void nula_read_source(unsigned row,uint32_t out[NULA_SCAN_WORDS]){
 if(nula_reader){if(nula_reader(row,out))nula_packed_reads++;else nula_rgb_reads++;out[240]=0;}
 else memcpy(out,nula_source_rows[nula_first_lcd_row(row)],NULA_SCAN_WORDS*sizeof(uint32_t));
}
static uint32_t nula_refill_misses, nula_copy_max_us, nula_refill_calls, nula_commit_max_us;
/* Sample one IRQ per 64, changing phase each 64-IRQ group to avoid always
 * measuring the same repeated row. Unsigned sums wrap; compare short deltas. */
static bool nula_measure;
static struct {
    uint32_t irqs, samples, irq_us, read_us, commit_us, rows, read_max_us;
    uint32_t prefills, prefill_us;
} nula_perf;

static void __not_in_flash_func(nula_prefill)(void) {
    if (!nula_rgb565) return;
    uint32_t perf_begin=time_us_32();
    for (uint i=0;i<NULA_SCAN_ROWS;i++)
        nula_read_source(i,nula_scan_pixels[i]);
    nula_perf.prefills++;nula_perf.prefill_us+=time_us_32()-perf_begin;
    nula_completed=-1;
    dma_irqn_acknowledge_channel(2,lcd_dma2);
}

/* Current source row being read by DMA, or 256 at the NULL sentinel.
 * Pointer-loader IRQ is raised after its read pointer has advanced. */
static inline unsigned nula_active_source(void) {
    uintptr_t ptr=dma_hw->ch[lcd_dma2].read_addr;
    uintptr_t base=(uintptr_t)row_table;
    if (ptr<base+sizeof(*row_table) || ptr>base+(BOARD_DISPLAY_HEIGHT+1)*sizeof(*row_table))
        return NULA_SOURCE_ROWS;
    return nula_source_row((unsigned)((ptr-base)/sizeof(*row_table))-1);
}

static void __not_in_flash_func(nula_refill_body)(void) {
    if (!dma_irqn_get_channel_status(2,lcd_dma2)) return;
    dma_irqn_acknowledge_channel(2,lcd_dma2);
    if (!nula_rgb565) return;
    int completed=(int)nula_active_source()-1;
    if (completed<=nula_completed) return; /* includes repeated LCD rows */
    uint32_t begin=time_us_32();
    while (nula_completed<completed) {
        unsigned target=(unsigned)++nula_completed+NULA_SCAN_ROWS;
        if (target>=NULA_SOURCE_ROWS) continue;
        /* PSRAM may stall arbitrarily. Fetch into a spare SRAM row first;
         * only publish if the target remains ahead after that fetch. */
        if (target<nula_active_source()+3) {
            nula_refill_misses++;
            continue;
        }
        uint32_t read_begin=nula_measure?time_us_32():0;
        nula_read_source(target,nula_copy_row);
        if(nula_measure){
            uint32_t dt=time_us_32()-read_begin;
            nula_perf.read_us+=dt;nula_perf.rows++;
            if(dt>nula_perf.read_max_us)nula_perf.read_max_us=dt;
        }
        /* SRAM-only commit is short and cannot be interrupted after its
         * deadline check. Two source rows leave at least one full LCD line
         * period (~34us) even at the end of the current source row. */
        uint32_t irq=save_and_disable_interrupts();
        uint32_t commit_begin=time_us_32();
        if(target>=nula_active_source()+2)
            memcpy(nula_scan_pixels[target%NULA_SCAN_ROWS],nula_copy_row,sizeof nula_copy_row);
        else nula_refill_misses++;
        uint32_t commit_elapsed=time_us_32()-commit_begin;
        if(commit_elapsed>nula_commit_max_us)nula_commit_max_us=commit_elapsed;
        if(nula_measure)nula_perf.commit_us+=commit_elapsed;
        restore_interrupts(irq);
    }
    uint32_t elapsed=time_us_32()-begin;
    if(elapsed>nula_copy_max_us)nula_copy_max_us=elapsed;
    nula_refill_calls++;
}

static void __not_in_flash_func(nula_refill_isr)(void) {
    uint32_t seq=++nula_perf.irqs;
    nula_measure=(seq&63u)==((seq>>6)&63u);
    uint32_t begin=nula_measure?time_us_32():0;
    nula_refill_body();
    if(nula_measure){nula_perf.samples++;nula_perf.irq_us+=time_us_32()-begin;}
    nula_measure=false;
}

#endif

// Called only in the vertical blank interrupt, before frame DMA starts.
static void __not_in_flash_func(publish_rows)(void) {
    const uint16_t *const *rows=__atomic_exchange_n(&pending_rows,NULL,__ATOMIC_ACQUIRE);
    if(!rows)return;
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    if(nula_rgb565){nula_source_rows=rows;rows=nula_scan_rows;}
    else nula_source_rows=NULL;
#endif
    row_table=rows;
#if PRESTO_LCD_TIMING_DMA
    row_table_1=&rows[1];
    dma_hw->ch[frame_dma2].read_addr=(uintptr_t)&rows[0];
#endif
}

// RP2350-E5: disabling just the row DMA is insufficient. The timing reload can
// chain through frame_dma/frame_dma2 and write the row channel's trigger alias.
// Quiesce the whole display graph before aborting any channel; an in-flight
// write can still retire during abort, so rebuild pointers only after all aborts.
static void __not_in_flash_func(restart_rows)(void) {
    const uint channels[] = {
#if PRESTO_LCD_TIMING_DMA
        timing_dma, timing_dma2, frame_dma, frame_dma2,
#endif
        lcd_dma2, lcd_dma
    };
    for (uint i = 0; i < count_of(channels); i++)
        hw_clear_bits(&dma_hw->ch[channels[i]].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    pio_sm_set_enabled(lcd_pio, parallel_sm, false);
#if PRESTO_LCD_TIMING_DMA
    pio_sm_set_enabled(timing_pio, timing_sm, false);
#endif
    for (uint i = 0; i < count_of(channels); i++) dma_channel_abort(channels[i]);

#if PRESTO_NULA_DISPLAY_EXPERIMENT
    if(nula_switch_pending){
        // The classic program's allocation remains reserved. The shorter RGB
        // program replaces its instructions only while the entire graph is off.
        const pio_program_t* program=nula_switch_rgb565?&st7701_nula_rgb565_program:&st7701_rgbe_program;
        for(uint i=0;i<program->length;i++)lcd_pio->instr_mem[i]=program->instructions[i];
        pio_sm_set_wrap(lcd_pio,parallel_sm,
            nula_switch_rgb565?st7701_nula_rgb565_wrap_target:st7701_rgbe_wrap_target,
            nula_switch_rgb565?st7701_nula_rgb565_wrap:st7701_rgbe_wrap);
        nula_rgb565=nula_switch_rgb565;
        nula_switch_pending=false;
    }
#endif
    publish_rows();
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    nula_prefill();
    dma_irqn_set_channel_enabled(2,lcd_dma2,nula_rgb565);
    dma_irqn_acknowledge_channel(2,lcd_dma2);
#endif
    dma_channel_set_read_addr(lcd_dma2, &row_table[1], false);
    dma_channel_set_trans_count(lcd_dma2, 1, false);
    dma_channel_set_read_addr(lcd_dma, row_table[0], false);
    dma_channel_set_trans_count(lcd_dma, DISPLAY_ROW_WORDS, false);
    pio_sm_clear_fifos(lcd_pio, parallel_sm);
    pio_sm_restart(lcd_pio, parallel_sm);
    load_colours();
    sm_exec(pio_encode_jmp(DISPLAY_ROW_START));
    pio_interrupt_clear(lcd_pio, 0);
    pio_interrupt_clear(lcd_pio, 4);
#if PRESTO_LCD_TIMING_DMA
    // Restart at line zero rather than resuming a possibly half-completed
    // timing/frame chain. This changes timing only on an actual resync.
    dma_channel_set_read_addr(timing_dma, timing_table, false);
    dma_channel_set_trans_count(timing_dma, count_of(timing_table), false);
    dma_channel_set_read_addr(timing_dma2, &timing_table_addr, false);
    dma_channel_set_trans_count(timing_dma2, 1, false);
    row_table_1 = &row_table[1];
    dma_channel_set_read_addr(frame_dma, &row_table_1, false);
    dma_channel_set_trans_count(frame_dma, 1, false);
    dma_channel_set_read_addr(frame_dma2, &row_table[0], false);
    dma_channel_set_trans_count(frame_dma2, 1, false);
    pio_sm_clear_fifos(timing_pio, timing_sm);
    pio_sm_restart(timing_pio, timing_sm);
    pio_sm_exec(timing_pio, timing_sm, pio_encode_jmp(timing_offset + st7701_timing_wrap_target));
    pio_interrupt_clear(lcd_pio, 1);
#endif
    // AL1_CTRL does not trigger a transfer. Arm every destination before either
    // producer starts, with the new row table and PIO state already published.
    for (uint i = 0; i < count_of(channels); i++)
        hw_set_bits(&dma_hw->ch[channels[i]].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    pio_sm_set_enabled(lcd_pio, parallel_sm, true);
    dma_channel_start(lcd_dma);
#if PRESTO_LCD_TIMING_DMA
    frame_time_us = time_us_32() + (TIMING_V_BACK * line_ns) / 1000;
    dma_channel_start(timing_dma);
    pio_sm_set_enabled(timing_pio, timing_sm, true);
#endif
}

static void __not_in_flash_func(frame_start_isr)(void) {
    if (lcd_pio->irq & 0x2) {
        // start of frame (the front porch)
        hw_clear_bits(&lcd_pio->irq, 0x2);
        uint32_t now = time_us_32();
        if (last_isr_us && now - last_isr_us > period_us + period_us / 2)
            missed_frames += (now - last_isr_us + period_us / 2) / period_us - 1;
        last_isr_us = now;
        frame_count++;
#if PRESTO_LCD_TIMING_DMA
        // how late: the line the timing DMA is feeding (a line or two ahead of the panel, the
        // FIFO's depth), from the frame interrupt's line
        uint32_t line = (dma_hw->ch[timing_dma].read_addr - (uintptr_t) timing_table) / 16;
        uint32_t late = (line + TIMING_V_FRONT - TIMING_V_DISPLAY) % TIMING_V_FRONT;
        uint32_t late_us = (late * line_ns) / 1000;
        if (late_us > late_max_us) late_max_us = late_us;
        frame_time_us = now - late_us + display_offset_us;
        if (late >= TIMING_V_FRONT - TIMING_V_DISPLAY - 4) {
            // the DMA has started the next frame's rows already (or is about to): leave them be
            late_frames++;
            __sev();
            return;
        }
        // in step: the last frame's rows all sent (lcd_dma2 past the table's NULL), the pixel
        // program waiting for the next. Out of step (it never has been seen to be), stop the rows
        // and restart the program; the DMA starts the next frame.
        if (!dma_channel_is_busy(lcd_dma) && dma_hw->ch[lcd_dma2].read_addr == (uintptr_t) &row_table[BOARD_DISPLAY_HEIGHT + 1] &&
            pio_sm_is_tx_fifo_empty(lcd_pio, parallel_sm)) {
            publish_rows();
#if PRESTO_NULA_DISPLAY_EXPERIMENT
            nula_prefill();
#endif
            __sev();
            return;
        }
        resyncs++;
        restart_rows();
#else
        // (the timing from an interrupt too: the rows restarted here, each frame)
        frame_time_us = now + display_offset_us;
        restart_rows();
#endif
        __sev();
    }
}

static void lcd_command(uint8_t cmd, size_t len, const char *data) {
    uint16_t buf[20];
    gpio_put(LCD_CS, 0);
    uint16_t c = cmd;  // 9th bit (D/CX) = 0 for command
    spi_write16_blocking(LCD_SPI, &c, 1);
    if (data) {
        for (size_t i = 0; i < len; i++) buf[i] = 0x100 | (uint8_t) data[i];
        spi_write16_blocking(LCD_SPI, buf, len);
    }
    gpio_put(LCD_CS, 1);
}

#define CMD(c, s) lcd_command(c, sizeof(s) - 1, s)

static void lcd_panel_init(void) {
    CMD(0x01, "");                 // SWRESET
    sleep_ms(150);
    CMD(0xFF, "\x77\x01\x00\x00\x10");  // BK0
    CMD(0xC0, "\x3b\x00");         // 480 lines
    CMD(0xC1, "\x0d\x02");         // porch
    CMD(0xC2, "\x31\x01");
    CMD(0xCD, "\x08");
    CMD(0xB0, "\x00\x11\x18\x0e\x11\x06\x07\x08\x07\x22\x04\x12\x0f\xaa\x31\x18");
    CMD(0xB1, "\x00\x11\x19\x0e\x12\x07\x08\x08\x08\x22\x04\x11\x11\xa9\x32\x18");
    CMD(0xC3, "\x80\x2e\x0e");     // HV mode
    CMD(0xFF, "\x77\x01\x00\x00\x11");  // BK1
    CMD(0xB0, "\x60");
    CMD(0xB1, "\x32");
    CMD(0xB2, "\x07");
    CMD(0xB3, "\x80");
    CMD(0xB5, "\x49");
    CMD(0xB7, "\x85");
    CMD(0xB8, "\x21");
    CMD(0xC1, "\x78");
    CMD(0xC2, "\x78");
    // panel specific, undocumented (from Pimoroni)
    CMD(0xE0, "\x00\x1b\x02");
    CMD(0xE1, "\x08\xa0\x00\x00\x07\xa0\x00\x00\x00\x44\x44");
    CMD(0xE2, "\x11\x11\x44\x44\xed\xa0\x00\x00\xec\xa0\x00\x00");
    CMD(0xE3, "\x00\x00\x11\x11");
    CMD(0xE4, "\x44\x44");
    CMD(0xE5, "\x0a\xe9\xd8\xa0\x0c\xeb\xd8\xa0\x0e\xed\xd8\xa0\x10\xef\xd8\xa0");
    CMD(0xE6, "\x00\x00\x11\x11");
    CMD(0xE7, "\x44\x44");
    CMD(0xE8, "\x09\xe8\xd8\xa0\x0b\xea\xd8\xa0\x0d\xec\xd8\xa0\x0f\xee\xd8\xa0");
    CMD(0xEB, "\x02\x00\xe4\xe4\x88\x00\x40");
    CMD(0xEC, "\x3c\x00");
    CMD(0xED, "\xab\x89\x76\x54\x02\xff\xff\xff\xff\xff\xff\x20\x45\x67\x98\xba");
    lcd_command(0x36, 1, "\x00");
    CMD(0xFF, "\x77\x01\x00\x00\x13");  // BK3
    CMD(0xE5, "\xe4");
    CMD(0xFF, "\x77\x01\x00\x00\x00");  // banks off
    CMD(0x3A, "\x66");             // COLMOD 18bpp
    lcd_command(0x36, 1, "\x00");  // MADCTL, rotation 0
    CMD(0xFF, "\x77\x01\x00\x00\x10");
    lcd_command(0xC7, 1, "\x00");  // SDIR
    CMD(0xFF, "\x77\x01\x00\x00\x00");
    CMD(0x21, "");                 // INVON
    sleep_ms(1);
    CMD(0x11, "");                 // SLPOUT
    sleep_ms(120);
    CMD(0x29, "");                 // DISPON
    sleep_ms(50);
}

void board_display_backlight(uint8_t brightness) {
    uint16_t value;
    if (brightness == 0) value = 0;
    else if (brightness == 255) value = BACKLIGHT_PWM_TOP;
    else value = 181 + (brightness * brightness) / 85;
    pwm_set_gpio_level(LCD_BACKLIGHT, value);
}

void board_display_init(const uint16_t *const *rows) {
    row_table = rows;

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_wrap(&cfg, BACKLIGHT_PWM_TOP);
    pwm_init(pwm_gpio_to_slice_num(LCD_BACKLIGHT), &cfg, true);
    gpio_set_function(LCD_BACKLIGHT, GPIO_FUNC_PWM);
    board_display_backlight(0);

    parallel_sm = pio_claim_unused_sm(lcd_pio, true);
    timing_sm = pio_claim_unused_sm(timing_pio, true);
#if !PRESTO_LCD_TIMING_DMA
    uint timing_offset;
#endif
    timing_offset = pio_add_program(timing_pio, &st7701_timing_program);
    // the pixel program has PIO1 to itself, at offset 0 (it jumps to absolute addresses). Never
    // panic here: this runs on core 1 while core 0 waits for it, so the board would just hang
    rgbe_ok = pio_can_add_program_at_offset(lcd_pio, &st7701_rgbe_program, 0);
    if (rgbe_ok) pio_add_program_at_offset(lcd_pio, &st7701_rgbe_program, 0);

    spi_init(LCD_SPI, 8000000);
    gpio_init(LCD_CS);
    gpio_set_dir(LCD_CS, GPIO_OUT);
    gpio_put(LCD_CS, 1);
    gpio_set_function(LCD_DAT, GPIO_FUNC_SPI);
    gpio_set_function(LCD_CLK, GPIO_FUNC_SPI);
    spi_set_format(LCD_SPI, 9, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    pio_gpio_init(timing_pio, LCD_HSYNC);
    pio_gpio_init(timing_pio, LCD_VSYNC);
    pio_gpio_init(lcd_pio, LCD_DE);
    pio_gpio_init(timing_pio, LCD_DOT_CLK);
    for (uint i = 0; i < 16; i++) pio_gpio_init(lcd_pio, LCD_D0 + i);
    // panel is 18 bit; tie the two low bits off
    for (uint i = 16; i < 18; i++) {
        gpio_init(LCD_D0 + i);
        gpio_set_dir(LCD_D0 + i, GPIO_OUT);
        gpio_put(LCD_D0 + i, false);
    }
    pio_sm_set_consecutive_pindirs(lcd_pio, parallel_sm, LCD_D0, 16, true);
    pio_sm_set_consecutive_pindirs(lcd_pio, parallel_sm, LCD_DE, 1, true);
    pio_sm_set_consecutive_pindirs(timing_pio, timing_sm, LCD_HSYNC, 2, true);
    pio_sm_set_consecutive_pindirs(timing_pio, timing_sm, LCD_DOT_CLK, 1, true);

    pio_sm_config c = st7701_rgbe_program_get_default_config(0);
    sm_config_set_out_pins(&c, LCD_D0, 16);
    sm_config_set_sideset_pins(&c, LCD_DE);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_out_shift(&c, true, true, 32);
    sm_config_set_in_shift(&c, false, false, 32);

    const uint32_t max_pio_clk = 34 * MHZ;
    uint32_t clk_div = (clock_get_hz(clk_sys) + max_pio_clk - 1) / max_pio_clk;
    if (clk_div & 1) clk_div++;
    sm_config_set_clkdiv_int_frac8(&c, clk_div >> 1, 0);
    pio_sm_init(lcd_pio, parallel_sm, st7701_rgbe_offset_row_start, &c);
    load_colours();
    pio_sm_set_enabled(lcd_pio, parallel_sm, true);

    c = st7701_timing_program_get_default_config(timing_offset);
    sm_config_set_out_pins(&c, LCD_HSYNC, 2);
    sm_config_set_sideset_pins(&c, LCD_DOT_CLK);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_out_shift(&c, false, true, 32);
    sm_config_set_clkdiv_int_frac8(&c, clk_div, 0);
    pio_sm_init(timing_pio, timing_sm, timing_offset, &c);
    pio_sm_set_enabled(timing_pio, timing_sm, true);
    // for board_display_frame_time_us / board_display_scan_row: the timing program takes two of its
    // cycles per dot; the frame interrupt comes at the start of the front porch
    line_ns = (uint32_t) (((uint64_t) (TIMING_H_FRONT + TIMING_H_PULSE + TIMING_H_BACK + TIMING_H_DISPLAY)
                           * clk_div * 2 * 1000000000ull) / clock_get_hz(clk_sys));
    display_offset_us = ((PRESTO_LCD_V_FRONT_PORCH + TIMING_V_BACK) * line_ns) / 1000;
    period_us = board_display_frame_period_us();

    lcd_dma = dma_claim_unused_channel(true);
    lcd_dma2 = dma_claim_unused_channel(true);
    dma_channel_config dc = dma_channel_get_default_config(lcd_dma);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);   // the panel must never wait for other DMA
    channel_config_set_dreq(&dc, pio_get_dreq(lcd_pio, parallel_sm, true));
    channel_config_set_chain_to(&dc, lcd_dma2);
    dma_channel_configure(lcd_dma, &dc, &lcd_pio->txf[parallel_sm], NULL, BOARD_DISPLAY_ROW_WORDS, false);

    // reloads lcd_dma's read address (and retriggers it) from the row table
    dc = dma_channel_get_default_config(lcd_dma2);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);   // the panel must never wait for other DMA
    channel_config_set_read_increment(&dc, false);
    // steps through the row table: each completed line loads (and starts) the next address
    channel_config_set_read_increment(&dc, true);
    dma_channel_configure(lcd_dma2, &dc, &dma_hw->ch[lcd_dma].al3_read_addr_trig, &row_table[BOARD_DISPLAY_HEIGHT + 1], 1, false);

#if PRESTO_NULA_DISPLAY_EXPERIMENT
    for(uint i=0;i<BOARD_DISPLAY_HEIGHT;i++)nula_scan_rows[i]=(const uint16_t*)nula_scan_pixels[nula_source_row(i)%NULA_SCAN_ROWS];
    nula_scan_rows[BOARD_DISPLAY_HEIGHT]=NULL;
    nula_cache_lock=spin_lock_instance(spin_lock_claim_unused(true));
    irq_set_exclusive_handler(DMA_IRQ_2,nula_refill_isr);
    /* Equal priority prevents frame restart preempting a refill midway. */
    irq_set_priority(DMA_IRQ_2,0x40);
    irq_set_enabled(DMA_IRQ_2,true);
#endif
    lcd_panel_init();

#if PRESTO_LCD_TIMING_DMA
    for (uint row = 0; row < TIMING_V_FRONT; row++)
        for (uint phase = 0; phase < 4; phase++) timing_table[row * 4 + phase] = timing_word(row, phase);
    timing_dma = dma_claim_unused_channel(true);
    timing_dma2 = dma_claim_unused_channel(true);
    frame_dma = dma_claim_unused_channel(true);
    frame_dma2 = dma_claim_unused_channel(true);
    dc = dma_channel_get_default_config(timing_dma);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);   // the panel must never wait for other DMA
    channel_config_set_dreq(&dc, pio_get_dreq(timing_pio, timing_sm, true));
    channel_config_set_chain_to(&dc, timing_dma2);
    dma_channel_configure(timing_dma, &dc, &timing_pio->txf[timing_sm], timing_table, count_of(timing_table), false);
    // reloads the table address into timing_dma, which retriggers it
    dc = dma_channel_get_default_config(timing_dma2);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);   // the panel must never wait for other DMA
    channel_config_set_read_increment(&dc, false);
    channel_config_set_chain_to(&dc, frame_dma);    // and then the next frame's rows
    dma_channel_configure(timing_dma2, &dc, &dma_hw->ch[timing_dma].al3_read_addr_trig, &timing_table_addr, 1, false);
    // the next frame's rows: lcd_dma2 back to the table's second entry, the first row into lcd_dma
    row_table_1 = &row_table[1];
    dc = dma_channel_get_default_config(frame_dma);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);
    channel_config_set_read_increment(&dc, false);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_chain_to(&dc, frame_dma2);
    dma_channel_configure(frame_dma, &dc, &dma_hw->ch[lcd_dma2].read_addr, &row_table_1, 1, false);
    dc = dma_channel_get_default_config(frame_dma2);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_high_priority(&dc, true);
    channel_config_set_read_increment(&dc, false);
    channel_config_set_write_increment(&dc, false);
    dma_channel_configure(frame_dma2, &dc, &dma_hw->ch[lcd_dma].al3_read_addr_trig, &row_table[0], 1, false);
    dma_channel_start(timing_dma);
#else
    hw_set_bits(&timing_pio->inte1, 0x010 << timing_sm);  // TX not full
    irq_set_exclusive_handler(pio_get_irq_num(timing_pio, 1), timing_isr);
    irq_set_priority(pio_get_irq_num(timing_pio, 1), 0x40);
    irq_set_enabled(pio_get_irq_num(timing_pio, 1), true);
#endif

    hw_set_bits(&lcd_pio->inte0, 0x200);  // PIO irq 1: start of frame
    irq_set_exclusive_handler(pio_get_irq_num(lcd_pio, 0), frame_start_isr);
    irq_set_priority(pio_get_irq_num(lcd_pio, 0), 0x40);
    irq_set_enabled(pio_get_irq_num(lcd_pio, 0), true);

    sleep_ms(50);
    board_display_backlight(255);
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    display_owner_core=get_core_num();
    display_initialized=true;
#endif
}

const uint16_t *const *board_display_get_rows(void) {
    const uint16_t *const *pending=__atomic_load_n(&pending_rows,__ATOMIC_ACQUIRE);
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    if(nula_rgb565)return pending?pending:nula_source_rows;
#endif
    return pending?pending:row_table;
}

void board_display_set_rows(const uint16_t *const *rows) {
    __atomic_store_n(&pending_rows,rows,__ATOMIC_RELEASE);
}

#if PRESTO_NULA_DISPLAY_EXPERIMENT
/* Experimental synchronous ownership transfer. The caller must have stopped
 * rendering and serialized all row-table publishers. Never call from an ISR
 * or a different core. rows and its pixels must remain alive until a later
 * successful transfer. No allocation and no SRAM fallback occurs here. */
bool board_display_switch_nula(bool rgb565,const uint16_t* const* rows){
    if(!display_initialized || !rgbe_ok || get_core_num()!=display_owner_core ||
       __get_current_exception() || !rows || rows[BOARD_DISPLAY_HEIGHT]!=NULL)return false;
    for(uint i=0;i<BOARD_DISPLAY_HEIGHT;i++)if(!rows[i] || ((uintptr_t)rows[i]&3))return false;
    /* The caller supplies the documented 256-to-480 row map. Reject any
     * other layout before touching display ownership. */
    if(rgb565)for(uint i=0;i<BOARD_DISPLAY_HEIGHT;i++)
        if(rows[i]!=rows[nula_first_lcd_row(nula_source_row(i))])return false;
    uint32_t irq=save_and_disable_interrupts();
    nula_switch_rgb565=rgb565;
    nula_switch_pending=true;
    __atomic_store_n(&pending_rows,rows,__ATOMIC_RELEASE);
    restart_rows();
    restore_interrupts(irq);
    return true; // all old reads were aborted before new descriptors were armed
}
#endif

// a pixel code -> RGB565
static uint16_t rgb_for(uint code) {
    return (uint16_t) ((code & 4 ? 0xf800 : 0) | (code & 2 ? 0x07e0 : 0) | (code & 1 ? 0x001f : 0));
}

const uint16_t *board_display_row_rgb565(int row, uint16_t *buf) {
#if PRESTO_NULA_DISPLAY_EXPERIMENT
    if (nula_rgb565) {
        if (nula_reader) nula_reader(nula_source_row((unsigned)row), buf);
        else memcpy(buf, nula_source_rows[row], BOARD_DISPLAY_WIDTH * sizeof(*buf));
        for (int x = 0; x < BOARD_DISPLAY_WIDTH; x++)
            buf[x] = __builtin_bswap16((uint16_t)pins_for(buf[x]));
        return buf;
    }
#endif
    // expand a row to what the panel shows, as byte swapped RGB565
    const uint32_t *src = (const uint32_t *) row_table[row];
    for (int x = 0; x < BOARD_DISPLAY_WIDTH; x++)
        buf[x] = __builtin_bswap16(rgb_for((src[x >> 3] >> ((x & 7) * 4)) & 7));
    return buf;
}

const uint16_t *__not_in_flash_func(board_display_row)(int row) {
    return row_table[row];
}

uint32_t board_display_frames(void) {
    return frame_count;
}

uint32_t board_display_frame_time_us(void) {
    return frame_time_us;
}

int32_t board_display_scan_row(uint32_t now_us) {
    int32_t dt_us = (int32_t) (now_us - frame_time_us);
    if (dt_us < 0) return -(int32_t) (((uint32_t) -dt_us * 1000u) / line_ns) - 1;
    return (int32_t) (((uint32_t) dt_us * 1000u) / line_ns);
}

uint32_t board_display_frame_lines(void) {
    return TIMING_V_FRONT;
}

uint32_t board_display_frame_period_us(void) {
    // dot clocks a frame over the dot clock (clk_sys / clk_div / 2: the timing program takes
    // two of its cycles per dot)
    const uint32_t max_pio_clk = 34 * MHZ;
    uint32_t clk_div = (clock_get_hz(clk_sys) + max_pio_clk - 1) / max_pio_clk;
    if (clk_div & 1) clk_div++;
    uint64_t dots = (uint64_t) TIMING_V_FRONT * (TIMING_H_FRONT + TIMING_H_PULSE + TIMING_H_BACK + TIMING_H_DISPLAY);
    return (uint32_t) ((dots * clk_div * 2 * 1000000ull) / clock_get_hz(clk_sys));
}

void board_display_counters(uint32_t *late_max, uint32_t *rolled, uint32_t *missed, uint32_t *late) {
    *late_max = late_max_us;
    *rolled = resyncs;
    *missed = missed_frames;
    *late = late_frames;
}

void board_display_debug(void) {
    printf("LCD rgbe_ok=%d sm_pc=%u txlevel=%u stalled=%d dma_ctrl=%08x count=%08x read=%08x busy=%d frames=%u\n",
           rgbe_ok, pio_sm_get_pc(lcd_pio, parallel_sm),
           pio_sm_get_tx_fifo_level(lcd_pio, parallel_sm),
           !!(lcd_pio->fdebug & (1u << (PIO_FDEBUG_TXSTALL_LSB + parallel_sm))),
           (uint) dma_hw->ch[lcd_dma].ctrl_trig, (uint) dma_hw->ch[lcd_dma].transfer_count,
           (uint) dma_hw->ch[lcd_dma].read_addr, dma_channel_is_busy(lcd_dma), (uint) frame_count);
    hw_set_bits(&lcd_pio->fdebug, 1u << (PIO_FDEBUG_TXSTALL_LSB + parallel_sm));
}

#if PRESTO_NULA_RUNTIME_DIAG
void board_nula_display_diag(uint32_t out[8]) {
 out[0]=nula_rgb565;out[1]=resyncs;out[2]=missed_frames;out[3]=late_max_us;
 out[4]=nula_refill_misses;out[5]=nula_copy_max_us;out[6]=nula_refill_calls;out[7]=nula_commit_max_us;
}
#endif

#if PRESTO_NULA_DISPLAY_EXPERIMENT
void board_nula_perf_json(char *out,uint32_t size) {
    /* Only the small snapshot is interrupt-masked, never formatting. Core 0
     * owns these counters; API status is called on that same core. */
    uint32_t irq=save_and_disable_interrupts();
    typeof(nula_perf) p=nula_perf;
    uint32_t now=time_us_32();
    restore_interrupts(irq);
    snprintf(out,size,",\"nula_perf\":{\"version\":2,\"time_us\":%lu,\"irq_calls\":%lu,\"samples\":%lu,\"irq_us\":%lu,\"read_us\":%lu,\"commit_us\":%lu,\"rows\":%lu,\"read_max_us\":%lu,\"prefills\":%lu,\"prefill_us\":%lu,\"m0\":[%lu,%lu,%lu],\"m1\":[%lu,%lu,%lu],\"xip_ctrl\":%lu,\"packed_reads\":%lu,\"rgb_reads\":%lu}",
      (unsigned long)now,(unsigned long)p.irqs,(unsigned long)p.samples,(unsigned long)p.irq_us,
      (unsigned long)p.read_us,(unsigned long)p.commit_us,(unsigned long)p.rows,(unsigned long)p.read_max_us,
      (unsigned long)p.prefills,(unsigned long)p.prefill_us,
      (unsigned long)qmi_hw->m[0].timing,(unsigned long)qmi_hw->m[0].rfmt,(unsigned long)qmi_hw->m[0].rcmd,
      (unsigned long)qmi_hw->m[1].timing,(unsigned long)qmi_hw->m[1].rfmt,(unsigned long)qmi_hw->m[1].rcmd,
      (unsigned long)xip_ctrl_hw->ctrl,(unsigned long)nula_packed_reads,(unsigned long)nula_rgb_reads);
}
#endif
