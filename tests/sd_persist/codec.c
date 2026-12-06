#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "disc.h"
int main(int argc,char **argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);
 unsigned char *image=calloc(204800,1),sector[256];assert(image);
 size_t size=fread(image,1,204800,f);assert(size>512);fclose(f);
 struct disc d={0};uint32_t*p=calloc(DISC_TRACKS*DISC_BYTES_PER_TRACK,sizeof *p);assert(p);
 disc_init(&d,p,1,1);disc_load_ssd(&d,image,size);
 for(int t=0;t<80;t++)for(int s=0;s<10;s++){
  assert(disc_read_sector(&d,0,t,s,sector));assert(!memcmp(sector,image+(t*10+s)*256,256));
 }
 free(p);free(image);puts("PASS: real Master codec round-trips all 800 sectors of the short Solid Elite image, including zero expansion");
}
