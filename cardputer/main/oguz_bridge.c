#include "oguz_bridge.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

bool oguz_bridge_hex(const char *s,size_t n) {
    if(!s || strlen(s)!=n)return false;
    for(size_t i=0;i<n;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
/* Strict UTF-8; control/format labels cannot inject UI lines or bidi identity.
 * Bound both byte count and codepoints, with no lossy truncation. */
static bool label(const char *s,size_t bytes,size_t points) {
    if(!s || !*s || strlen(s)>bytes)return false;
    const unsigned char *p=(const unsigned char *)s;
    size_t count=0; bool nonspace=false;
    while(*p) {
        uint32_t c=*p++; unsigned n=0;
        if(c>=0xc2&&c<=0xdf){c&=31;n=1;}
        else if(c>=0xe0&&c<=0xef){c&=15;n=2;}
        else if(c>=0xf0&&c<=0xf4){c&=7;n=3;}
        else if(c>=0x80)return false;
        for(unsigned i=0;i<n;i++){if((*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&63);}
        if((n==1&&c<0x80)||(n==2&&c<0x800)||(n==3&&c<0x10000)||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return false;
        if(c<32||(c>=0x7f&&c<=0x9f)||c==0xad||c==0x61c||c==0x6dd||c==0x70f||c==0x180e||
           (c>=0x200b&&c<=0x200f)||(c>=0x2028&&c<=0x202e)||(c>=0x2060&&c<=0x206f)||
           c==0xfeff||(c>=0xfff9&&c<=0xfffb)||(c>=0xe0000&&c<=0xe007f))return false;
        if(c!=32&&c!=0xa0)nonspace=true;
        if(++count>points)return false;
    }
    return nonspace;
}
bool oguz_bridge_identity_valid(const oguz_bridge_identity_t *d) {
    return d && memchr(d->id,0,sizeof(d->id)) && memchr(d->name,0,sizeof(d->name)) &&
        memchr(d->os,0,sizeof(d->os)) && memchr(d->kind,0,sizeof(d->kind)) && oguz_bridge_hex(d->id,32) && label(d->name,160,80) && label(d->os,192,128) &&
        (!strcmp(d->kind,"pc")||!strcmp(d->kind,"pi")||!strcmp(d->kind,"android")||!strcmp(d->kind,"cardputer"));
}
bool oguz_bridge_filename_valid(const char *s) {
    if(!label(s,95,95)||s[0]=='.')return false;
    size_t n=strlen(s);
    if(s[n-1]=='.'||s[n-1]==' ')return false;
    return strpbrk(s,"/\\:*?\"<>|")==NULL;
}
void oguz_bridge_init(oguz_bridge_t *b,const char *id) {
    memset(b,0,sizeof(*b));
    if(oguz_bridge_hex(id,32))memcpy(b->own_id,id,33);
}
bool oguz_bridge_active(const oguz_bridge_t *b) {
    return b->transfer.state>=OGUZ_BRIDGE_PENDING&&b->transfer.state<=OGUZ_BRIDGE_RECEIVING;
}
void oguz_bridge_expire(oguz_bridge_t *b,uint64_t now) {
    for(unsigned i=0;i<OGUZ_BRIDGE_PEERS;i++)
        if(b->peers[i].used && now>=b->peers[i].seen && now-b->peers[i].seen>OGUZ_BRIDGE_STALE_MS)b->peers[i].used=false;
    if(oguz_bridge_active(b)&&now>=b->transfer.deadline)b->transfer.state=OGUZ_BRIDGE_EXPIRED;
}
static bool local_ip(const uint8_t *ip) {
    return ip && (ip[0]==10 || (ip[0]==172&&ip[1]>=16&&ip[1]<=31) ||
        (ip[0]==192&&ip[1]==168) || (ip[0]==169&&ip[1]==254));
}
/* Reject duplicate/unknown keys recursively, not cJSON's first-key-wins API. */
static bool keys(const cJSON *j,const char *const *expected,size_t n) {
    if(!cJSON_IsObject(j)||cJSON_GetArraySize(j)!=(int)n)return false;
    unsigned mask=0;
    for(const cJSON *p=j->child;p;p=p->next) {
        size_t i=0;for(;i<n;i++)if(p->string&&!strcmp(p->string,expected[i]))break;
        if(i==n||(mask&(1u<<i)))return false;
        mask|=1u<<i;
    }
    return true;
}
static bool string_field(const cJSON *j,const char *key,char *out,size_t cap) {
    const cJSON *p=cJSON_GetObjectItemCaseSensitive(j,key);
    if(!cJSON_IsString(p)||!p->valuestring||strlen(p->valuestring)>=cap)return false;
    strcpy(out,p->valuestring);return true;
}
/* Beacon grammar contains only objects, strings and positive decimal integers.
 * Reject null escapes (cJSON stores C strings), noninteger numerals and excessive
 * nesting before invoking the bounded-size allocator-backed parser. */
static bool lexical(const unsigned char *s,size_t n) {
    bool quoted=false,escape=false;unsigned depth=0,strings=0,separators=0;
    for(size_t i=0;i<n;i++) {
        unsigned char c=s[i];if(!c)return false;
        if(quoted) {
            if(c<32)return false;
            if(escape){if(c=='u' && i+4<n && !memcmp(s+i+1,"0000",4))return false;escape=false;}
            else if(c=='\\')escape=true;
            else if(c=='"')quoted=false;
        } else {
            if(c=='"'){if(++strings>32)return false;quoted=true;}
            else if(c=='{'){if(++depth>2)return false;}
            else if(c=='}'){if(!depth)return false;depth--;}
            else if(c==','){if(++separators>14)return false;}
            else if(c==':'||c==' '||c=='\n'||c=='\r'||c=='\t'||(c>='0'&&c<='9')){}
            else return false;
        }
    }
    return !quoted&&!escape&&!depth;
}
bool oguz_bridge_ingest(oguz_bridge_t *b,const void *raw,size_t n,const uint8_t ip[4],uint64_t now) {
    static const char *const outer[]={"service","protocol","kind","device","port","pin"};
    static const char *const inner[]={"id","name","os","kind"};
    if(!raw||!n||n>OGUZ_BRIDGE_MAX_BEACON||!local_ip(ip)||!lexical(raw,n))return false;
    const char *end=NULL;
    cJSON *j=cJSON_ParseWithLengthOpts(raw,n,&end,false);
    if(!j)return false;
    bool result=false; oguz_bridge_peer_t peer={0}; char service[16],event[8];
    while(end<(const char*)raw+n && (*end==' '||*end=='\r'||*end=='\n'||*end=='\t'))end++;
    const cJSON *d=cJSON_GetObjectItemCaseSensitive(j,"device");
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(j,"protocol"),*p=cJSON_GetObjectItemCaseSensitive(j,"port");
    if(end!=(const char*)raw+n || !keys(j,outer,6)||!keys(d,inner,4)||
       !string_field(j,"service",service,sizeof(service))||strcmp(service,"oguzkopru")||
       !cJSON_IsNumber(v)||v->valuedouble!=2||!cJSON_IsNumber(p)||p->valuedouble<1024||p->valuedouble>65535||floor(p->valuedouble)!=p->valuedouble||
       !string_field(j,"kind",event,sizeof(event))||(strcmp(event,"hello")&&strcmp(event,"bye"))||
       !string_field(j,"pin",peer.pin,sizeof(peer.pin))||!oguz_bridge_hex(peer.pin,64)||
       !string_field(d,"id",peer.device.id,sizeof(peer.device.id))||
       !string_field(d,"name",peer.device.name,sizeof(peer.device.name))||
       !string_field(d,"os",peer.device.os,sizeof(peer.device.os))||
       !string_field(d,"kind",peer.device.kind,sizeof(peer.device.kind))||!oguz_bridge_identity_valid(&peer.device)||
       !strcmp(peer.device.id,b->own_id))goto done;
    peer.port=(uint16_t)p->valuedouble;memcpy(peer.ip,ip,4);peer.seen=now;peer.used=true;
    oguz_bridge_expire(b,now);
    int vacant=-1;
    for(unsigned i=0;i<OGUZ_BRIDGE_PEERS;i++) {
        oguz_bridge_peer_t *old=&b->peers[i];
        if(!old->used){if(vacant<0)vacant=(int)i;continue;}
        if(strcmp(old->device.id,peer.device.id))continue;
        if(memcmp(old->ip,ip,4)||strcmp(old->pin,peer.pin)||old->port!=peer.port)goto done;
        if(!strcmp(event,"bye"))old->used=false;else *old=peer;
        result=true;goto done;
    }
    if(vacant>=0&&!strcmp(event,"hello")){b->peers[vacant]=peer;result=true;}
done:cJSON_Delete(j);return result;
}
int oguz_bridge_advertisement(char *out,size_t cap,const oguz_bridge_identity_t *d,uint16_t port,const char *pin,bool bye) {
    if(!out||!cap||!oguz_bridge_identity_valid(d)||port<1024||!oguz_bridge_hex(pin,64))return -1;
    cJSON *j=cJSON_CreateObject(),*identity=cJSON_CreateObject();
    if(!j||!identity){cJSON_Delete(j);cJSON_Delete(identity);return -1;}
    bool ok=cJSON_AddStringToObject(j,"service","oguzkopru")&&cJSON_AddNumberToObject(j,"protocol",2)&&
        cJSON_AddStringToObject(j,"kind",bye?"bye":"hello")&&cJSON_AddNumberToObject(j,"port",port)&&
        cJSON_AddStringToObject(j,"pin",pin)&&cJSON_AddStringToObject(identity,"id",d->id)&&
        cJSON_AddStringToObject(identity,"name",d->name)&&cJSON_AddStringToObject(identity,"os",d->os)&&
        cJSON_AddStringToObject(identity,"kind",d->kind);
    if(!cJSON_AddItemToObject(j,"device",identity)){cJSON_Delete(identity);ok=false;}
    if(ok)ok=cJSON_PrintPreallocated(j,out,(int)(cap>OGUZ_BRIDGE_MAX_BEACON+1?OGUZ_BRIDGE_MAX_BEACON+1:cap),false);
    cJSON_Delete(j);return ok?(int)strlen(out):-1;
}
bool oguz_bridge_offer(oguz_bridge_t *b,const oguz_bridge_identity_t *sender,const char *name,uint64_t bytes,const char *sha,const char *id,uint64_t now) {
    oguz_bridge_expire(b,now);
    if(oguz_bridge_active(b)||!oguz_bridge_identity_valid(sender)||!oguz_bridge_filename_valid(name)||
       bytes>OGUZ_BRIDGE_MAX_FILE||!oguz_bridge_hex(sha,64)||!oguz_bridge_hex(id,32))return false;
    oguz_bridge_transfer_t *t=&b->transfer;memset(t,0,sizeof(*t));t->sender=*sender;
    strcpy(t->name,name);strcpy(t->sha256,sha);strcpy(t->id,id);t->bytes=(uint32_t)bytes;
    t->state=OGUZ_BRIDGE_PENDING;t->deadline=now+OGUZ_BRIDGE_REQUEST_MS;return true;
}
bool oguz_bridge_approve(oguz_bridge_t *b,bool allow,uint64_t now) {
    oguz_bridge_expire(b,now);if(b->transfer.state!=OGUZ_BRIDGE_PENDING)return false;
    b->transfer.state=allow?OGUZ_BRIDGE_APPROVED:OGUZ_BRIDGE_REJECTED;
    b->transfer.deadline=now+OGUZ_BRIDGE_TRANSFER_MS;return true;
}
bool oguz_bridge_progress(oguz_bridge_t *b,size_t length,uint64_t now) {
    oguz_bridge_expire(b,now);oguz_bridge_transfer_t *t=&b->transfer;
    if(t->state!=OGUZ_BRIDGE_APPROVED&&t->state!=OGUZ_BRIDGE_RECEIVING)return false;
    if(length>t->bytes-t->progress){t->state=OGUZ_BRIDGE_FAILED;return false;}
    t->progress+=(uint32_t)length;t->state=OGUZ_BRIDGE_RECEIVING;return true;
}
bool oguz_bridge_finish(oguz_bridge_t *b,const char *sha,uint64_t now) {
    oguz_bridge_expire(b,now);oguz_bridge_transfer_t *t=&b->transfer;
    if(t->state!=OGUZ_BRIDGE_APPROVED&&t->state!=OGUZ_BRIDGE_RECEIVING)return false;
    bool ok=t->progress==t->bytes&&sha&&!strcmp(t->sha256,sha);
    t->state=ok?OGUZ_BRIDGE_COMPLETED:OGUZ_BRIDGE_FAILED;return ok;
}
void oguz_bridge_cancel(oguz_bridge_t *b) {
    if(oguz_bridge_active(b))b->transfer.state=OGUZ_BRIDGE_CANCELLED;
}
