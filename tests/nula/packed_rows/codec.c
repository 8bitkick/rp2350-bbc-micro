#include "codec.h"
#include <string.h>
int packed_row_encode(struct packed_row* out,const uint32_t rgb[240]){
    int8_t slots[32];memset(slots,-1,sizeof slots);
    unsigned count=0;
    for(unsigned word=0;word<60;word++){
        uint32_t packed=0;
        for(unsigned x=0;x<8;x++){
            unsigned pos=word*8+x;
            uint16_t color=(uint16_t)(rgb[pos/2]>>((pos&1)*16));
            unsigned hash=((uint32_t)color*2654435761u)>>27;
            int slot;
            for(;;){
                slot=slots[hash];
                if(slot<0){
                    if(count==16)return 0;
                    slot=(int)count++;slots[hash]=(int8_t)slot;
                    out->palette[slot]=color;break;
                }
                if(out->palette[slot]==color)break;
                hash=(hash+1)&31;
            }
            packed|=(uint32_t)slot<<(x*4);
        }
        out->indices[word]=packed;
    }
    out->colors=count;
    return 1;
}
void packed_row_decode(uint32_t rgb[240],const struct packed_row* in){
    for(unsigned i=0;i<60;i++){
        uint32_t x=in->indices[i];
        for(unsigned j=0;j<4;j++,x>>=8)
            rgb[i*4+j]=in->palette[x&15]|((uint32_t)in->palette[(x>>4)&15]<<16);
    }
}
