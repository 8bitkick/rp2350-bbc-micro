/* Included only by the host harness: observe the unmodified RGB bridge and
 * compare every eligible packed row with its independently rendered RGB row. */
#include "codec.c"
#include "direct.c"

static uint64_t packed_probe_triples;
static uint64_t packed_probe_rows,packed_probe_ok,packed_probe_mixed,packed_probe_tags;
static int packed_probe_palette_changed;
static struct nula_scanline* packed_probe_line;
static const uint32_t* packed_probe_input;
extern const uint8_t* render_nula_test_tags(struct render_struct*);
static void packed_probe_palette(struct nula_scanline* s,const uint16_t colors[16]){
 if(s->words)packed_probe_palette_changed=1;
 packed_probe_line=s;
 nula_palette_batch(s,colors);
}
static void packed_probe_write(struct nula_framebuffer* f,unsigned row,const uint32_t rgb[240]){
 struct packed_row p;uint32_t decoded[240];
 packed_probe_rows++;
 if(packed_probe_palette_changed)packed_probe_mixed++;
 else if(packed_probe_line && packed_row_direct(&p,packed_probe_input,
          render_nula_test_tags(bbc_get_render(s_p_bbc)),packed_probe_line->palette)){
  packed_row_decode(decoded,&p);
  if(memcmp(rgb,decoded,sizeof decoded)){fprintf(stderr,"packed row mismatch row=%u\n",row);abort();}
  packed_probe_ok++;
  struct triple_row triple;
  if(triple_row_encode(&triple,packed_probe_input,render_nula_test_tags(bbc_get_render(s_p_bbc)),packed_probe_line->palette)){
   triple_row_decode(decoded,&triple);assert(!memcmp(rgb,decoded,sizeof decoded));packed_probe_triples++;
  }
 }else packed_probe_tags++;
 packed_probe_palette_changed=0;
 nula_fb_write_row(f,row,rgb);
}
#define nula_palette_batch packed_probe_palette
#define nula_fb_write_row packed_probe_write
