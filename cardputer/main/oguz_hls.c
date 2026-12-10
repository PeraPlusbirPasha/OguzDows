#include "oguz_hls.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
bool oguz_hls_resolve(const char *base, const char *uri, char *out, size_t cap) {
    const bool base_https = base && !strncmp(base,"https://",8);
    if (!base || !uri || !out || !cap || (!base_https && strncmp(base,"http://",7))) return false;
    if (!*uri || strlen(uri) >= OGUZ_HLS_URL) return false;
    for (const char *p=uri; *p; ++p) if ((unsigned char)*p <= 32 || *p=='\\' || *p=='#' || *p=='\"' || *p=='\'' || *p=='<' || *p=='>') return false;
    const size_t base_scheme = base_https ? 8u : 7u;
    int n;
    if (!strncmp(uri,"https://",8)) n=snprintf(out,cap,"%s",uri);
    else if (!strncmp(uri,"http://",7)) {
        /* An HTTPS playlist must not be downgraded to cleartext. */
        if (base_https) return false;
        n=snprintf(out,cap,"%s",uri);
    } else if (!strncmp(uri,"//",2)) n=snprintf(out,cap,"%s%s",base_https?"https:":"http:",uri);
    else {
        if (strchr(uri,':')) return false;
        const char *host=base+base_scheme; size_t origin=base_scheme+strcspn(host,"/?#");
        size_t prefix=origin;
        if (*uri != '/') {
            size_t path_end=strcspn(base,"?#");
            for (size_t i=origin; i<path_end; ++i) if (base[i]=='/') prefix=i;
            n=snprintf(out,cap,"%.*s/%s",(int)prefix,base,uri);
        } else n=snprintf(out,cap,"%.*s%s",(int)origin,base,uri);
    }
    if (n<0 || (size_t)n>=cap || strlen(out)<12) return false;
    const size_t out_scheme = !strncmp(out,"https://",8) ? 8u : 7u;
    if (strncmp(out,"https://",8) && strncmp(out,"http://",7)) return false;
    size_t host_len=strcspn(out+out_scheme,"/?#");
    if (!host_len) return false;
    for (size_t i=out_scheme; i<out_scheme+host_len; ++i)
        if (!isalnum((unsigned char)out[i]) && !strchr(".:-[]",out[i])) return false;
    /* Normalize dot path segments, without altering an opaque query string. */
    char normalized[OGUZ_HLS_URL];
    size_t origin=out_scheme+strcspn(out+out_scheme,"/?#"), used=origin;
    if (origin>=sizeof(normalized)) return false;
    memcpy(normalized,out,origin);
    const char *p=out+origin;
    while (*p && *p!='?') {
        if (*p=='/') ++p;
        size_t len=strcspn(p,"/?");
        if (len==2 && !memcmp(p,"..",2)) {
            while (used>origin && normalized[used-1]!='/') --used;
            if (used>origin) --used;
        } else if (len && !(len==1 && *p=='.')) {
            if (used+len+1>=sizeof(normalized)) return false;
            normalized[used++]='/'; memcpy(normalized+used,p,len); used+=len;
        }
        p+=len;
    }
    size_t tail=strlen(p);
    if (used+tail>=cap || used+tail>=sizeof(normalized)) return false;
    memcpy(normalized+used,p,tail+1); memcpy(out,normalized,used+tail+1);
    return true;
}
bool oguz_hls_parse(const char *text, const char *base, oguz_hls_playlist_t *out) {
    if (!text || !out || strncmp(text,"#EXTM3U",7)) return false;
    memset(out,0,sizeof(*out)); out->target_seconds=4;
    bool variant=false;
    while (*text) {
        size_t len=strcspn(text,"\r\n");
        char line[OGUZ_HLS_URL];
        if (len>=sizeof(line)) return false;
        memcpy(line,text,len); line[len]=0; text+=len;
        while (*text=='\r' || *text=='\n') ++text;
        if (!strncmp(line,"#EXT-X-KEY:",11) && !strstr(line,"METHOD=NONE")) out->unsupported=true;
        if (!strncmp(line,"#EXT-X-MAP:",11) || !strncmp(line,"#EXT-X-BYTERANGE:",17)) out->unsupported=true;
        if (!strncmp(line,"#EXT-X-MEDIA-SEQUENCE:",22)) out->sequence=strtoull(line+22,NULL,10);
        if (!strncmp(line,"#EXT-X-TARGETDURATION:",22)) {
            unsigned t=(unsigned)strtoul(line+22,NULL,10); out->target_seconds=t<1?1:t>30?30:t;
        }
        if (!strcmp(line,"#EXT-X-ENDLIST")) out->end=true;
        if (!strncmp(line,"#EXT-X-STREAM-INF:",18)) { out->master=true; variant=true; }
        if (line[0] && line[0]!='#') {
            if (out->master && !variant) continue;
            if (out->count==OGUZ_HLS_SEGMENTS) {
                /* Keep the live edge, advancing sequence with evicted rows. */
                memmove(out->urls,out->urls+1,(OGUZ_HLS_SEGMENTS-1)*OGUZ_HLS_URL);
                --out->count; ++out->sequence;
            }
            if (!oguz_hls_resolve(base,line,out->urls[out->count],OGUZ_HLS_URL)) return false;
            ++out->count;
            if (variant) break; /* first advertised variant; never download video concurrently */
        }
    }
    return out->count>0 && !out->unsupported;
}
void oguz_ts_init(oguz_ts_t *t) {
    memset(t,0,sizeof(*t)); t->pmt_pid=t->audio_pid=0x1fff; t->last_cc=-1;
}
static void table(oguz_ts_t *t, bool pat, const uint8_t *p, size_t n, bool start) {
    uint8_t *buf=pat?t->pat:t->pmt; size_t *len=pat?&t->pat_len:&t->pmt_len;
    if (start) {
        if (!n || (size_t)p[0]+1>n) { *len=0; return; }
        size_t skip=(size_t)p[0]+1; p+=skip; n-=skip; *len=0;
    }
    if (*len+n>1024) { *len=0; return; }
    memcpy(buf+*len,p,n); *len+=n;
    if (*len<3) return;
    size_t need=3+(((size_t)buf[1]&15u)<<8)+buf[2];
    if (need>1024 || need<12 || *len<need) return;
    if (pat && buf[0]==0) {
        for (size_t i=8; i+4<=need-4; i+=4) if (buf[i] || buf[i+1]) {
            t->pmt_pid=(uint16_t)(((uint16_t)(buf[i+2]&31u)<<8)|buf[i+3]); break;
        }
    } else if (!pat && buf[0]==2 && need>=16) {
        size_t info=(((size_t)buf[10]&15u)<<8)|buf[11];
        for (size_t i=12+info; i+5<=need-4;) {
            size_t es=(((size_t)buf[i+3]&15u)<<8)|buf[i+4];
            if (buf[i]==0x0f) t->audio_pid=(uint16_t)(((uint16_t)(buf[i+1]&31u)<<8)|buf[i+2]);
            i+=5+es;
        }
    }
    *len=0;
}
static bool packet(oguz_ts_t *t, oguz_hls_emit_t emit, void *ctx) {
    const uint8_t *b=t->packet;
    if (b[1]&0x80 || b[3]&0xc0) return true; /* damaged/scrambled */
    uint16_t pid=(uint16_t)(((uint16_t)(b[1]&31u)<<8)|b[2]);
    bool start=(b[1]&0x40)!=0; unsigned control=(b[3]>>4)&3u;
    if (!(control&1u)) return true;
    size_t pos=4;
    if (control&2u) pos+=1u+b[4];
    if (pos>=188) return true;
    if (pid==0 || pid==t->pmt_pid) { table(t,pid==0,b+pos,188-pos,start); return true; }
    if (pid!=t->audio_pid) return true;
    int cc=b[3]&15;
    if (cc==t->last_cc) return true;
    if (t->last_cc>=0 && cc!=((t->last_cc+1)&15) && !start) { t->pes_ready=false; t->pes_len=0; }
    t->last_cc=cc;
    if (start) { t->pes_len=0; t->pes_need=9; t->pes_ready=false; }
    while (pos<188 && !t->pes_ready) {
        if (!t->pes_need || t->pes_len>=sizeof(t->pes)) return true;
        t->pes[t->pes_len++]=b[pos++];
        if (t->pes_len==9) {
            if (t->pes[0] || t->pes[1] || t->pes[2]!=1) { t->pes_need=0; return true; }
            t->pes_need=9u+t->pes[8];
        }
        if (t->pes_len==t->pes_need) t->pes_ready=true;
    }
    return !t->pes_ready || pos==188 || emit(b+pos,188-pos,ctx);
}
bool oguz_ts_feed(oguz_ts_t *t, const uint8_t *data, size_t n, oguz_hls_emit_t emit, void *ctx) {
    if (!t || !data || !emit) return false;
    for (size_t i=0;i<n;++i) {
        if (!t->used && data[i]!=0x47) continue;
        t->packet[t->used++]=data[i];
        if (t->used==188) { t->used=0; if (!packet(t,emit,ctx)) return false; }
    }
    return true;
}
