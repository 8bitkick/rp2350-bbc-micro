/* Unit test the production cache selection and registration rules. */
#define BEEBJIT_DISC_COMPACT 1
#define BEEBJIT_RECLAIM_DISC_CACHE 1
#define BEEBJIT_DISC_MAX_TRACKS 80
#include "../../src/cores/beebjit/disc.c"
#include <stdlib.h>
static unsigned released;
void util_free(void* p){if(p)released++;free(p);}
static void lazy(struct disc_struct*d,int s,uint32_t t){(void)d;(void)s;(void)t;}
static struct disc_track* add(struct disc_struct*d,unsigned n,unsigned age){
 struct disc_track*t=calloc(1,sizeof *t);assert(t);t->last_used=age;d->lower_side.p_tracks[n]=t;d->num_tracks++;return t;
}
int main(void){
 struct disc_struct a={0},b={0};
 disc_set_lazy_build(&a,lazy,calloc(1,1),1,80);
 struct disc_track*written=add(&a,0,0);written->is_written=1;
 a.p_track=add(&a,1,1);add(&a,2,5);add(&a,3,3);
 assert(disc_reclaim_clean_cache()==1 && !a.lower_side.p_tracks[3] && a.num_tracks==3);
 assert(a.lower_side.p_tracks[0]==written && a.lower_side.p_tracks[1]==a.p_track);
 a.is_lazy_building=1;assert(!disc_reclaim_clean_cache());a.is_lazy_building=0;
 a.is_dirty=1;assert(!disc_reclaim_clean_cache());a.is_dirty=0;
 assert(disc_reclaim_clean_cache()==1 && !a.lower_side.p_tracks[2]);
 assert(!disc_reclaim_clean_cache());
 disc_set_lazy_build(&b,lazy,calloc(1,1),1,80);add(&b,0,1);
 assert(disc_reclaim_clean_cache()==1 && b.num_tracks==0);
 disc_free_tracks(&b);assert(s_reclaim_discs==&a);
 disc_free_tracks(&a);assert(!s_reclaim_discs && !disc_reclaim_clean_cache());
 // Surface reload unregisters the old image and can register a new one.
 disc_set_lazy_build(&a,lazy,calloc(1,1),1,80);add(&a,0,0);disc_free_tracks(&a);
 assert(!s_reclaim_discs);
 assert(released==9);
 puts("PASS: clean LRU eviction; written, dirty and active/nested-build protection; multiple discs; unregister/reload; exhausted cache");
}
