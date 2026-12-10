#include "oguz_radio_catalog.h"
#include "oguz_hls.h"
#include "aacdec.h"
#ifdef OGUZ_EXTERNAL_WORKSPACE_TEST
static void *mp3_work;
#define MINIMP3_EXTERNAL_SCRATCH mp3_work
#endif
#define MINIMP3_ONLY_MP3
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static unsigned char elementary[512*1024];static size_t used;
static bool emit(const uint8_t*b,size_t n,void*ctx){(void)ctx;assert(used+n<=sizeof(elementary));memcpy(elementary+used,b,n);used+=n;return true;}
#ifdef OGUZ_EXTERNAL_WORKSPACE_TEST
static void release_work(void){free(mp3_work);}
#endif
int main(int argc,char**argv){
#ifdef OGUZ_EXTERNAL_WORKSPACE_TEST
 mp3_work=calloc(1,sizeof(mp3dec_scratch_t));assert(mp3_work);atexit(release_work);
#endif
 if(argc==1){for(size_t i=0;i<OGUZ_RADIO_PRESET_COUNT;i++){const oguz_radio_preset_t*p=oguz_radio_preset(i);assert(p&&p->stream.name[0]&&p->genre[0]);assert(oguz_m3u_valid_stream_url(p->stream.url));}assert(!oguz_radio_preset(OGUZ_RADIO_PRESET_COUNT));printf("PASS:%u flash presets, HTTP(S) URLs, bounds\n",(unsigned)OGUZ_RADIO_PRESET_COUNT);return 0;}
 if(argc==2){
    unsigned char bad[4096];short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];mp3dec_t d;mp3dec_frame_info_t info;
#ifdef OGUZ_EXTERNAL_WORKSPACE_TEST
    void *saved=mp3_work;mp3_work=NULL;memset(&info,0xff,sizeof(info));mp3dec_init(&d);
    assert(mp3dec_decode_frame(&d,(const uint8_t*)"not audio",9,pcm,&info)==0&&info.frame_bytes==0);mp3_work=saved;
#endif
    uint32_t rng=0x12345678;
    for(int trial=0;trial<2000;trial++){
        for(size_t j=0;j<sizeof(bad);j++){rng=rng*1664525u+1013904223u;bad[j]=(uint8_t)(rng>>24);}
        if(trial%2==0)memset(bad,trial%256,sizeof(bad));
        mp3dec_init(&d);memset(&info,0,sizeof(info));
        (void)mp3dec_decode_frame(&d,bad,trial%sizeof(bad),pcm,&info);
        assert(info.frame_bytes>=0&&info.frame_bytes<=(int)(trial%sizeof(bad)));
    }
    puts("PASS:2000 malformed/truncated/random MP3 payloads; NULL external workspace fails safely");return 0;
 }
 assert(argc==4);FILE*f=fopen(argv[1],"rb");assert(f);unsigned char*b=malloc(1024*1024);size_t n=fread(b,1,1024*1024,f);fclose(f);assert(n);unsigned char*data=b;
 if(!strcmp(argv[2],"ts")){oguz_ts_t ts;oguz_ts_init(&ts);for(size_t p=0;p<n;p+=137)assert(oguz_ts_feed(&ts,b+p,n-p<137?n-p:137,emit,NULL));data=elementary;n=used;assert(n);}
 unsigned frames=0;size_t pos=0;uint64_t hash=1469598103934665603ULL;
 if(!strcmp(argv[3],"aac")){HAACDecoder d=AACInitDecoder();assert(d);while(pos+7<n){int sync=AACFindSyncWord(data+pos,n-pos);if(sync<0)break;pos+=sync;if(pos+7>n)break;unsigned char*p=data+pos;size_t len=((size_t)(p[3]&3)<<11)|((size_t)p[4]<<3)|(p[5]>>5);if(len<7){pos++;continue;}if(pos+len>n)break;short pcm[2048];int left=len;int rc=AACDecode(d,&p,&left,pcm);assert(rc==0);AACFrameInfo info;AACGetLastFrameInfo(d,&info);assert(info.sampRateOut==44100||info.sampRateOut==48000);for(int j=0;j<info.outputSamps;j++){hash^=(uint16_t)pcm[j];hash*=1099511628211ULL;}frames++;pos+=len;}AACFreeDecoder(d);}
 else{mp3dec_t d;mp3dec_init(&d);while(pos<n){short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];mp3dec_frame_info_t info;int samples=mp3dec_decode_frame(&d,data+pos,n-pos,pcm,&info);if(info.frame_bytes<=0)break;pos+=info.frame_bytes;if(samples>0){for(int j=0;j<samples*info.channels;j++){hash^=(uint16_t)pcm[j];hash*=1099511628211ULL;}frames++;}}}
 assert(frames>3);printf("PASS: production decoder %s: %u frames PCM=%llx\n",argv[1],frames,(unsigned long long)hash);free(b);
}
