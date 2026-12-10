#include "oguz_hls.h"
#include "oguz_rss.h"
#include "aacdec.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t elementary[128*1024];
static size_t emitted;
static bool emit(const uint8_t *bytes, size_t n, void *ctx) {
    (void)ctx; assert(emitted+n <= sizeof(elementary)); memcpy(elementary+emitted,bytes,n); emitted+=n; return true;
}
static uint8_t *load(const char *name, size_t *n) {
    FILE *f=fopen(name,"rb"); assert(f); fseek(f,0,SEEK_END); long length=ftell(f); assert(length>0);
    *n=(size_t)length; rewind(f); uint8_t *b=malloc(*n+1); assert(b); assert(fread(b,1,*n,f)==*n); fclose(f); b[*n]=0; return b;
}
static unsigned decode(const uint8_t *data, size_t size, const char *output) {
    HAACDecoder decoder=AACInitDecoder(); assert(decoder);
    FILE *pcm=fopen(output,"wb"); assert(pcm);
    unsigned frames=0; size_t pos=0;
    while (pos+7<=size) {
        int sync=AACFindSyncWord((unsigned char *)data+pos,(int)(size-pos));
        if (sync<0) break; pos+=(size_t)sync;
        if (pos+7>size) break;
        const uint8_t *b=data+pos;
        size_t len=((size_t)(b[3]&3u)<<11)|((size_t)b[4]<<3)|(b[5]>>5);
        if (len<7) { ++pos; continue; }
        if (pos+len>size) break;
        short samples[2048]; unsigned char *in=(unsigned char *)b; int left=(int)len;
        int rc=AACDecode(decoder,&in,&left,samples); assert(rc==0);
        AACFrameInfo info; AACGetLastFrameInfo(decoder,&info);
        assert(info.nChans==2 && info.sampRateOut==44100 && info.outputSamps==2048);
        assert(fwrite(samples,sizeof(short),(size_t)info.outputSamps,pcm)==(size_t)info.outputSamps);
        ++frames; pos+=len;
    }
    fclose(pcm); AACFreeDecoder(decoder); assert(frames>=85); return frames;
}
int main(int argc, char **argv) {
    assert(argc>=5);
    char url[512]; oguz_hls_playlist_t p;
    assert(oguz_hls_resolve("https://example.org/live/master.m3u8?x=1","../seg/a.ts",url,sizeof(url)));
    assert(!strcmp(url,"https://example.org/seg/a.ts"));
    assert(!oguz_hls_resolve("https://x.org/a.m3u8","http://x.org/clear.ts",url,sizeof(url)));
    assert(!oguz_hls_resolve("https://x.org/a.m3u8","file:///tmp/a",url,sizeof(url)));
    assert(oguz_hls_resolve("http://x.org/live/a.m3u8","b.ts",url,sizeof(url)));
    assert(!strcmp(url,"http://x.org/live/b.ts"));
    assert(oguz_hls_parse("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=120000\na/b.m3u8\n","https://x.org/main.m3u8",&p));
    assert(p.master && p.count==1 && !strcmp(p.urls[0],"https://x.org/a/b.m3u8"));
    assert(oguz_hls_parse("#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:12345\n#EXT-X-TARGETDURATION:6\n#EXTINF:6,\na.ts\n#EXTINF:6,\nb.ts\n#EXT-X-ENDLIST\n","https://x.org/a.m3u8",&p));
    assert(p.sequence==12345 && p.count==2 && p.target_seconds==6 && p.end);
    assert(!oguz_hls_parse("#EXTM3U\n#EXT-X-KEY:METHOD=AES-128,URI=key\na.ts\n","https://x.org/a",&p));
    assert(!oguz_hls_parse("#EXTM3U\n#EXT-X-MAP:URI=init.mp4\na.m4s\n","https://x.org/a",&p));
    size_t n; uint8_t *aac=load(argv[1],&n); unsigned direct=decode(aac,n,argv[3]); free(aac);
    uint8_t *ts=load(argv[2],&n);
    /* Reconstruct identical AAC across every transport-packet chunk boundary. */
    uint8_t expected[128*1024]; size_t expected_len=0;
    for (size_t chunk=1;chunk<=193;++chunk) {
        oguz_ts_t demux; oguz_ts_init(&demux); emitted=0;
        for (size_t pos=0;pos<n;pos+=chunk) {
            size_t take=n-pos<chunk?n-pos:chunk;
            assert(oguz_ts_feed(&demux,ts+pos,take,emit,NULL));
        }
        assert(emitted>20000 && demux.audio_pid!=0x1fff);
        if (chunk==1) { expected_len=emitted; memcpy(expected,elementary,emitted); }
        else assert(expected_len==emitted && !memcmp(expected,elementary,emitted));
    }
    unsigned via_ts=decode(elementary,emitted,argv[4]); assert(direct==via_ts); free(ts);
    const char *xml="<rss><channel><title>TRT</title><item><title>Güncel</title><description><![CDATA[Bir <b>haber</b> özeti &amp; bilgi]]></description><link>https://example.org/haber</link><pubDate>Tue, 08 Dec 2026 12:00:00 +0300</pubDate></item></channel></rss>";
    for (size_t split=0;split<=strlen(xml);++split) {
        oguz_rss_parser_t feed; oguz_rss_init(&feed); oguz_rss_feed(&feed,xml,split); oguz_rss_feed(&feed,xml+split,strlen(xml)-split); oguz_rss_finish(&feed);
        assert(feed.count==1 && !strcmp(feed.items[0].title,"Güncel"));
        assert(strstr(feed.items[0].summary,"haber") && !strchr(feed.items[0].summary,'<'));
        assert(strstr(feed.items[0].summary,"& bilgi"));
        assert(!strcmp(feed.items[0].link,"https://example.org/haber"));
    }
    for (int i=5;i<argc;++i) {
        uint8_t *xml_bytes=load(argv[i],&n); oguz_rss_parser_t feed; oguz_rss_init(&feed);
        for (size_t pos=0;pos<n;pos+=37) oguz_rss_feed(&feed,(char *)xml_bytes+pos,n-pos<37?n-pos:37);
        oguz_rss_finish(&feed); assert(feed.count>0 && feed.items[0].title[0] && feed.items[0].link[0]);
        printf("RSS fixture %s: %u items, first: %s\n",argv[i],feed.count,feed.items[0].title); free(xml_bytes);
    }
    printf("PASS: HLS manifests, HTTPS URI resolution, explicit format rejection, TS demux at 193 chunk sizes; AAC-LC decoded %u stereo frames both direct and via TS; RSS text/source regressions\n",direct);
}
