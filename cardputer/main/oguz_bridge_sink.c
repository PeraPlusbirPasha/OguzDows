#define _POSIX_C_SOURCE 200809L
#include "oguz_bridge_sink.h"
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void hash_free(oguz_bridge_sink_t *s) {
    if(!s->hash_ready)return;
#ifdef ESP_PLATFORM
    mbedtls_sha256_free(&s->hash);
#else
    EVP_MD_CTX_free(s->hash);s->hash=NULL;
#endif
    s->hash_ready=false;
}
void oguz_bridge_sink_abort(oguz_bridge_sink_t *s,oguz_bridge_t *b) {
    if(s->file){fclose(s->file);s->file=NULL;}
    hash_free(s);
    if(s->partial[0])unlink(s->partial);
    if(s->directory[0])rmdir(s->directory);
    s->partial[0]=0;s->directory[0]=0;s->final[0]=0;
    oguz_bridge_cancel(b);
}
static bool fail(oguz_bridge_sink_t *s,oguz_bridge_t *b) {
    oguz_bridge_sink_abort(s,b);b->transfer.state=OGUZ_BRIDGE_FAILED;return false;
}
bool oguz_bridge_sink_begin(oguz_bridge_sink_t *s,oguz_bridge_t *b,const char *root,uint64_t free_bytes,uint64_t now) {
    oguz_bridge_expire(b,now);
    if(s->file||s->directory[0]||b->transfer.state!=OGUZ_BRIDGE_APPROVED||!root||
       !oguz_bridge_hex(b->transfer.id,32)||!oguz_bridge_filename_valid(b->transfer.name)||
       b->transfer.bytes>OGUZ_BRIDGE_MAX_FILE||free_bytes<(uint64_t)b->transfer.bytes+1024u*1024u)return false;
    /* Trusted root must already exist, not be a symlink. ESP FAT has no symlinks. */
    struct stat st;
#ifdef ESP_PLATFORM
    if(stat(root,&st)||!S_ISDIR(st.st_mode))return false;
#else
    if(lstat(root,&st)||!S_ISDIR(st.st_mode))return false;
#endif
    char dir[sizeof(s->directory)];
    int n=snprintf(dir,sizeof(dir),"%s/%s",root,b->transfer.id);
    if(n<0||(size_t)n>=sizeof(dir))return false;
    /* EEXIST is a refusal, including a stale directory or malicious symlink. */
    if(mkdir(dir,0700))return false;
    strcpy(s->directory,dir);
    n=snprintf(s->partial,sizeof(s->partial),"%s/.part",dir);
    if(n<0||(size_t)n>=sizeof(s->partial))return fail(s,b);
    n=snprintf(s->final,sizeof(s->final),"%s/%s",dir,b->transfer.name);
    if(n<0||(size_t)n>=sizeof(s->final))return fail(s,b);
    int flags=O_WRONLY|O_CREAT|O_EXCL;
#ifdef O_NOFOLLOW
    flags|=O_NOFOLLOW;
#endif
    int fd=open(s->partial,flags,0600);
    if(fd<0)return fail(s,b);
    s->file=fdopen(fd,"wb");
    if(!s->file){close(fd);return fail(s,b);}
#ifdef ESP_PLATFORM
    mbedtls_sha256_init(&s->hash);s->hash_ready=true;
    if(mbedtls_sha256_starts(&s->hash,0))return fail(s,b);
#else
    s->hash=EVP_MD_CTX_new();s->hash_ready=s->hash!=NULL;
    if(!s->hash_ready||EVP_DigestInit_ex(s->hash,EVP_sha256(),NULL)!=1)return fail(s,b);
#endif
    return true;
}
bool oguz_bridge_sink_write(oguz_bridge_sink_t *s,oguz_bridge_t *b,const void *data,size_t n,uint64_t now) {
    if(!s->file||!s->hash_ready)return false;
    /* A single bounded buffer belongs to network transport, never a full file. */
    if(n>4096||(!data&&n)||!oguz_bridge_progress(b,n,now))return fail(s,b);
    if(!n)return true;
    if(fwrite(data,1,n,s->file)!=n)return fail(s,b);
#ifdef ESP_PLATFORM
    if(mbedtls_sha256_update(&s->hash,data,n))return fail(s,b);
#else
    if(EVP_DigestUpdate(s->hash,data,n)!=1)return fail(s,b);
#endif
    return true;
}
bool oguz_bridge_sink_commit(oguz_bridge_sink_t *s,oguz_bridge_t *b,uint64_t now) {
    if(!s->file||!s->hash_ready)return false;
    unsigned char digest[32];char hex[65];
#ifdef ESP_PLATFORM
    if(mbedtls_sha256_finish(&s->hash,digest))return fail(s,b);
#else
    unsigned size=0;
    if(EVP_DigestFinal_ex(s->hash,digest,&size)!=1||size!=32)return fail(s,b);
#endif
    hash_free(s);
    for(unsigned i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",digest[i]);
    if(!oguz_bridge_finish(b,hex,now))return fail(s,b);
    if(fflush(s->file))return fail(s,b);
    if(fsync(fileno(s->file)))return fail(s,b);
    int status=fclose(s->file);s->file=NULL;
    if(status)return fail(s,b);
    /* No other transfer reuses this private, exclusively created directory.
     * Final name cannot equal .part. Refuse an unexpected preexisting target. */
    struct stat st;
#ifdef ESP_PLATFORM
    int exists=stat(s->final,&st);
#else
    int exists=lstat(s->final,&st);
#endif
    if(!exists||rename(s->partial,s->final))return fail(s,b);
    s->partial[0]=0;s->directory[0]=0;
    return true;
}
