#include "triple.h"
#include <string.h>
int triple_row_encode(struct triple_row* out,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]){
 int black=-1;
 for(unsigned i=0;i<16;i++)if(palette[i]==0){black=(int)i;break;}
 for(unsigned i=0;i<20;i++){
  uint32_t packed=0;
  for(unsigned j=0;j<4;j++){
   unsigned k=4*i+j;uint32_t w=indices[k];
   if(tags[k]!=1){
    if(tags[k]!=0 || black<0)return 0;
    w=(uint32_t)black*0x11111111u;
   }
   /* Pixels 3 and 7 are discarded by the established 640->480 scaler. */
   uint32_t pair=w&0x000f000fu;
   if((w&0x0fff0fffu)!=pair*0x111u)return 0;
   packed|=((pair&15)|((pair>>12)&240))<<(8*j);
  }
  out->indices[i]=packed;
 }
 memcpy(out->palette,palette,32);return 1;
}
void triple_row_decode(void* output,const struct triple_row* in){
 unsigned char* rgb=output;
 for(unsigned i=0;i<20;i++){
  uint32_t w=in->indices[i];
  for(unsigned j=0;j<4;j++,w>>=8){
   uint32_t a=in->palette[w&15],b=in->palette[(w>>4)&15];
   uint32_t v=a|(a<<16);memcpy(rgb,&v,4);v=a|(b<<16);memcpy(rgb+4,&v,4);v=b|(b<<16);memcpy(rgb+8,&v,4);rgb+=12;
  }
 }
}
