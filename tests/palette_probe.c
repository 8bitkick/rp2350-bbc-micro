/* Isolated probe of the actual renderer; no firmware integration. */
#include "../src/cores/beebjit/render.c"
#include <stdio.h>
static uint16_t rgb565(uint32_t c) {
  return ((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x001f);
}
int main(void) {
  struct render_struct r = {0};
  unsigned seen[65536] = {0}, unique = 0;
  for (unsigned colour=0; colour<4096; ++colour) {
    unsigned red=(colour>>8)*17, green=((colour>>4)&15)*17, blue=(colour&15)*17;
    uint32_t argb=0xff000000u|(red<<16)|(green<<8)|blue;
    for (unsigned slot=0;slot<16;++slot) {
      render_set_physical_color(&r,slot,slot^7);
      render_set_palette(&r,slot,argb);
      assert(render_get_display_color(&r,slot)==argb);
      struct render_character_2MHz ch={0};
      render_set_table_pixel(&ch,0,argb);
#if BEEBJIT_RENDER_PACKED4
      assert((ch.host_pixels[0]&15)==(((blue>>7)&1)|((green>>6)&2)|((red>>5)&4)));
#else
      assert(ch.host_pixels[0]==argb);
#endif
    }
    unsigned pixel=rgb565(argb);
    if(!seen[pixel]++)++unique;
  }
  assert(unique==4096);
  /* Proposed scanout lookup: two palette indices per byte -> two RGB565 pixels. */
  uint32_t pair[256];uint16_t pal[16];
  for(unsigned i=0;i<16;++i)pal[i]=rgb565(0xff000000u | (i*17u<<16) | ((15-i)*17u<<8) | i*17u);
  for(unsigned i=0;i<256;++i)pair[i]=pal[i&15]|((uint32_t)pal[i>>4]<<16);
  for(unsigned i=0;i<256;++i){assert((pair[i]&65535)==pal[i&15]);assert((pair[i]>>16)==pal[i>>4]);}
  printf("PASS: 4096 colours x 16 slots; RGB565 retains 4096 unique values; 256 pair lookups. packed=%d renderer_bytes=%zu pair_table_bytes=%zu palette_bytes=%zu\n",BEEBJIT_RENDER_PACKED4,sizeof r,sizeof pair,sizeof pal);
}
