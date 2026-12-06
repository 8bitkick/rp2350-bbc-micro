#include "direct.h"
#include <string.h>
int packed_row_direct(struct packed_row* out,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]){
 int black=-1;
 for(unsigned i=0;i<16;i++)if(palette[i]==0){black=(int)i;break;}
 for(unsigned i=0;i<80;i++)if(tags[i]!=1 && (tags[i]!=0 || black<0))return 0;
 memcpy(out->palette,palette,32);out->colors=16;
 for(unsigned i=0;i<20;i++){
  uint32_t v[4];
  for(unsigned j=0;j<4;j++){
   unsigned k=i*4+j;
   uint32_t w=tags[k]?indices[k]:(uint32_t)black*0x11111111u;
   v[j]=(w&0xfffu)|((w>>4)&0xfff000u);
  }
  out->indices[i*3]=v[0]|(v[1]<<24);
  out->indices[i*3+1]=(v[1]>>8)|(v[2]<<16);
  out->indices[i*3+2]=(v[2]>>16)|(v[3]<<8);
 }
 return 1;
}
