/* Deterministic malformed beacon smoke corpus. Host ASan/UBSan only. */
#include "oguz_bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t random_state=23;
static uint32_t next(void){random_state^=random_state<<13;random_state^=random_state>>17;random_state^=random_state<<5;return random_state;}
int main(void) {
    oguz_bridge_t b;oguz_bridge_identity_t d={0};
    memset(d.id,'a',32);strcpy(d.name,"Cardputer ADV");strcpy(d.os,"OguzDows 2.3 development");strcpy(d.kind,"cardputer");
    char pin[65];memset(pin,'b',64);pin[64]=0;
    char good[1201],fuzz[1201];const uint8_t ip[4]={192,168,1,7};
    int count=oguz_bridge_advertisement(good,sizeof(good),&d,14977,pin,false);assert(count>0);
    for(unsigned i=0;i<50000;i++) {
        oguz_bridge_init(&b,"ffffffffffffffffffffffffffffffff");
        size_t n;
        if(i&1){memcpy(fuzz,good,(size_t)count);n=(size_t)count;
            for(unsigned j=0,jmax=1+next()%12;j<jmax;j++)fuzz[next()%n]=(char)next();
            if(i&2)n=next()%(n+1);
        }else{n=next()%sizeof(fuzz);for(size_t k=0;k<n;k++)fuzz[k]=(char)next();}
        (void)oguz_bridge_ingest(&b,fuzz,n,ip,i);
        oguz_bridge_expire(&b,50000);
    }
    /* Nonterminated fixed arrays must be rejected without out-of-bounds reads. */
    memset(&d,'x',sizeof(d));assert(!oguz_bridge_identity_valid(&d));
    printf("50000 deterministic mutated/raw beacons passed; model=%zu transfer=%zu bytes\n",sizeof(b),sizeof(b.transfer));
    return 0;
}
