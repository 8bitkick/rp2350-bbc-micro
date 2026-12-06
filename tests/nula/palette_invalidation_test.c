#include "../../src/cores/beebjit/render.c"
#include <stdio.h>
int main(void){
 struct render_struct r={0};
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
 render_nula_enable_indexed(&r);
#endif

 r.render_tables_built=1;render_set_palette(&r,2,0xff123456);assert(r.render_tables_built==1);
 render_set_palette(&r,10,0xff000000);assert(r.render_tables_built==0);
 r.render_tables_built=1;render_set_palette(&r,10,0xff123456);assert(r.render_tables_built==1);
 render_set_palette(&r,10,0);assert(r.render_tables_built==0);
 r.render_tables_built=1;render_set_palette(&r,10,0);assert(r.render_tables_built==1);
 puts("PASS: RGB-only writes retain bitmap tables; upper-slot flash transitions invalidate");
}
