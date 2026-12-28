#include "oguz_png.h"

#include <stdlib.h>
#include <string.h>

/* Streaming PNG reader: chunk framing -> zlib header -> inflate (puff-style
 * canonical Huffman, resumable symbol by symbol) -> row unfilter -> expand. */

#define PNG_MAX_DIM 1024u
#define PNG_MAX_ROWBYTES 8192u
#define PNG_WIN_SIZE 32768u

typedef struct {
    uint16_t count[16];
    uint16_t symbol[288];
} huff_t;

struct oguz_png_dec {
    FILE *f;
    uint32_t w, h;
    int bitdepth, colortype, interlace;
    int channels;       /* samples per pixel */
    int bpp_f;          /* filter bytes-per-pixel (ceil) */
    uint32_t rowbytes;  /* filtered bytes per row, without the filter byte */
    /* PNG chunk source (concatenates IDAT payloads). */
    uint32_t chunk_left; /* bytes left in the current chunk data */
    int in_idat;         /* currently serving IDAT data */
    int src_done;
    uint8_t inbuf[512];
    size_t in_len, in_pos;
    /* inflate bit reader */
    uint32_t bitbuf;
    int bitcnt;
    /* inflate state machine */
    int phase; /* 0 = block header, 1 = compressed data, 2 = done */
    int block_final;
    int block_type; /* 0 stored, 1 fixed, 2 dynamic */
    huff_t lit, dist;
    uint8_t lengths[288 + 32];
    uint32_t copy_left;
    uint32_t copy_dist;
    int err;
    /* history window (heap) */
    uint8_t *win;
    uint32_t win_pos; /* total produced */
    uint32_t rd_pos;  /* total consumed by the PNG layer */
    /* row assembly */
    uint8_t *prev_row;
    uint8_t *cur_row;
    uint32_t rows_done;
    uint8_t palette[256][3];
};

/* ---------------- PNG chunk source ---------------- */

static int src_fill(oguz_png_dec_t *d) {
    if (d->in_pos < d->in_len) return 1;
    if (d->src_done) return 0;
    d->in_len = fread(d->inbuf, 1, sizeof(d->inbuf), d->f);
    d->in_pos = 0;
    if (d->in_len == 0) { d->src_done = 1; return 0; }
    return 1;
}

/* Next byte of the current chunk's data, or -1. Handles chunk framing:
 * after a chunk's data + CRC, the next header is read; only IDAT payload
 * bytes are returned (header/init bytes are consumed by the caller logic
 * in oguz_png_open / src_next_idat_byte). */
static int src_chunk_byte(oguz_png_dec_t *d);

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Advance past the current chunk (data leftovers + CRC + header) until the
 * next IDAT chunk starts; sets chunk_left. Returns 1 if IDAT found. */
static int src_seek_idat(oguz_png_dec_t *d) {
    for (;;) {
        if (d->chunk_left > 0) { /* skip rest of current chunk data */
            uint32_t skip = d->chunk_left;
            d->chunk_left = 0;
            while (skip > 0) {
                if (!src_fill(d)) return 0;
                size_t take = d->in_len - d->in_pos;
                if (take > skip) take = skip;
                d->in_pos += take;
                skip -= (uint32_t)take;
            }
        }
        for (int i = 0; i < 4; ++i) { /* CRC of the chunk just skipped (ignored) */
            if (!src_fill(d)) return 0;
            ++d->in_pos;
        }
        uint8_t hdr[8];
        for (int i = 0; i < 8; ++i) {
            if (!src_fill(d)) return 0;
            hdr[i] = d->inbuf[d->in_pos++];
        }
        d->chunk_left = rd_be32(hdr);
        const bool is_idat = memcmp(hdr + 4, "IDAT", 4) == 0;
        if (is_idat) { d->in_idat = 1; return 1; }
    }
}

static int src_chunk_byte(oguz_png_dec_t *d) {
    for (;;) {
        if (d->chunk_left == 0) {
            if (!src_seek_idat(d)) return -1;
            continue;
        }
        if (!src_fill(d)) return -1;
        --d->chunk_left;
        return d->inbuf[d->in_pos++];
    }
}

/* ---------------- inflate (resumable) ---------------- */

static int inf_bits(oguz_png_dec_t *d, int need) {
    uint32_t val = d->bitbuf;
    while (d->bitcnt < need) {
        int b = src_chunk_byte(d);
        if (b < 0) { d->err = 1; return -1; }
        val |= (uint32_t)b << d->bitcnt;
        d->bitcnt += 8;
    }
    int out = (int)(val & ((need >= 32) ? 0xFFFFFFFFu : ((1u << need) - 1u)));
    d->bitbuf = val >> need;
    d->bitcnt -= need;
    return out;
}

static int huff_build(huff_t *h, const uint8_t *lengths, int n) {
    memset(h->count, 0, sizeof(h->count));
    for (int i = 0; i < n; ++i) {
        if (lengths[i] > 15) return -1;
        h->count[lengths[i]]++;
    }
    h->count[0] = 0;
    uint16_t offs[16];
    offs[1] = 0;
    for (int len = 1; len < 15; ++len) offs[len + 1] = offs[len] + h->count[len];
    int total = 0;
    for (int len = 1; len < 16; ++len) total += h->count[len];
    if (total > 288) return -1;
    for (int i = 0; i < n; ++i) {
        if (lengths[i] != 0) h->symbol[offs[lengths[i]]++] = (uint16_t)i;
    }
    return 0;
}

static int huff_decode(oguz_png_dec_t *d, const huff_t *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
        int bit = inf_bits(d, 1);
        if (bit < 0) return -1;
        code |= bit;
        int count = h->count[len];
        if (code - first < count) return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    d->err = 1;
    return -1;
}

static const uint16_t kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const uint8_t kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const uint16_t kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97,
    129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
    4097, 6145, 8193, 12289, 16385, 24577
};
static const uint8_t kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};
static const uint8_t kClenOrder[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static int inf_block_data(oguz_png_dec_t *d); /* fwd */
static int inf_new_block(oguz_png_dec_t *d); /* fwd */

/* Move to the next deflate block; returns 1 if a byte was produced while
 * starting it, 0 at stream end, -1 on error. */
static int inf_next_block(oguz_png_dec_t *d) {
    const uint32_t before = d->win_pos;
    if (inf_new_block(d) != 0) return -1;
    if (d->phase == 2) return 0;
    d->phase = 1; /* a block is now active, even if it has produced nothing yet */
    if (d->win_pos > before) return 1;
    return inf_block_data(d);
}

static int inf_new_block(oguz_png_dec_t *d) {
    int bf = inf_bits(d, 1);
    int bt = inf_bits(d, 2);
    if (bf < 0 || bt < 0) return -1;
    d->block_final = bf;
    d->block_type = bt;
    if (bt == 0) {
        /* stored: align to byte, LEN/NLEN, then copy via copy machinery with dist 0 */
        d->bitbuf = 0;
        d->bitcnt = 0;
        int len = inf_bits(d, 16), nlen = inf_bits(d, 16);
        if (len < 0 || nlen < 0) return -1;
        if ((((uint32_t)len ^ (uint32_t)nlen) & 0xFFFFu) != 0xFFFFu) { d->err = 1; return -1; }
        d->copy_left = (uint32_t)len & 0xFFFFu;
        d->copy_dist = 0; /* 0 = read fresh bytes from source */
        return 0;
    }
    if (bt == 1) {
        for (int i = 0; i < 288; ++i) d->lengths[i] = (uint8_t)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
        for (int i = 0; i < 32; ++i) d->lengths[288 + i] = 5;
    } else if (bt == 2) {
        int hlit = inf_bits(d, 5), hdist = inf_bits(d, 5), hclen = inf_bits(d, 4);
        if (hlit < 0 || hdist < 0 || hclen < 0) return -1;
        hlit += 257;
        hdist += 1;
        hclen += 4;
        if (hlit > 288 || hdist > 32) { d->err = 1; return -1; }
        uint8_t clen[19];
        memset(clen, 0, sizeof(clen));
        for (int i = 0; i < hclen; ++i) {
            int v = inf_bits(d, 3);
            if (v < 0) return -1;
            clen[kClenOrder[i]] = (uint8_t)v;
        }
        huff_t ch;
        if (huff_build(&ch, clen, 19) != 0) { d->err = 1; return -1; }
        int total = hlit + hdist;
        int idx = 0;
        while (idx < total) {
            int sym = huff_decode(d, &ch);
            if (sym < 0) return -1;
            if (sym < 16) {
                d->lengths[idx++] = (uint8_t)sym;
            } else if (sym == 16) {
                if (idx == 0) { d->err = 1; return -1; }
                int rep = 3 + inf_bits(d, 2);
                if (rep < 0 || idx + rep > total) { d->err = 1; return -1; }
                uint8_t prev = d->lengths[idx - 1];
                while (rep-- > 0) d->lengths[idx++] = prev;
            } else if (sym == 17) {
                int rep = 3 + inf_bits(d, 3);
                if (rep < 0 || idx + rep > total) { d->err = 1; return -1; }
                while (rep-- > 0) d->lengths[idx++] = 0;
            } else {
                int rep = 11 + inf_bits(d, 7);
                if (rep < 0 || idx + rep > total) { d->err = 1; return -1; }
                while (rep-- > 0) d->lengths[idx++] = 0;
            }
        }
    } else {
        d->err = 1;
        return -1;
    }
    if (huff_build(&d->lit, d->lengths, 288) != 0 ||
        huff_build(&d->dist, d->lengths + 288, 32) != 0) { d->err = 1; return -1; }
    { const int r = inf_block_data(d); return r < 0 ? -1 : 0; } /* 0/1 both mean OK here */
}

/* Produce at least one byte (or finish / fail). Returns 1 if a byte was
 * produced, 0 at stream end, -1 on error. */
static int inf_block_data(oguz_png_dec_t *d) {
    if (d->copy_left > 0) {
        if (d->copy_dist == 0) { /* stored block: fresh source bytes */
            int b = src_chunk_byte(d);
            if (b < 0) { d->err = 1; return -1; }
            d->win[d->win_pos & (PNG_WIN_SIZE - 1u)] = (uint8_t)b;
            ++d->win_pos;
            --d->copy_left;
            return 1;
        }
        uint32_t from = d->win_pos - d->copy_dist;
        d->win[d->win_pos & (PNG_WIN_SIZE - 1u)] = d->win[from & (PNG_WIN_SIZE - 1u)];
        ++d->win_pos;
        --d->copy_left;
        return 1;
    }
    if (d->block_type == 0) { /* stored block finished */
        if (d->block_final) { d->phase = 2; return 0; }
        d->phase = 0;
        return inf_next_block(d);
    }
    int sym = huff_decode(d, &d->lit);
    if (sym < 0) return -1;
    if (sym < 256) {
        d->win[d->win_pos & (PNG_WIN_SIZE - 1u)] = (uint8_t)sym;
        ++d->win_pos;
        return 1;
    }
    if (sym == 256) {
        if (d->block_final) { d->phase = 2; return 0; }
        d->phase = 0;
        return inf_next_block(d);
    }
    sym -= 257;
    if (sym >= 29) { d->err = 1; return -1; }
    int len = kLenBase[sym];
    if (kLenExtra[sym] > 0) {
        int ex = inf_bits(d, kLenExtra[sym]);
        if (ex < 0) return -1;
        len += ex;
    }
    int dsym = huff_decode(d, &d->dist);
    if (dsym < 0 || dsym >= 30) { d->err = 1; return -1; }
    int dist = kDistBase[dsym];
    if (kDistExtra[dsym] > 0) {
        int ex = inf_bits(d, kDistExtra[dsym]);
        if (ex < 0) return -1;
        dist += ex;
    }
    if ((uint32_t)dist > d->win_pos) { d->err = 1; return -1; }
    d->copy_left = (uint32_t)len;
    d->copy_dist = (uint32_t)dist;
    return inf_block_data(d); /* emit first copied byte now */
}

static int png_byte(oguz_png_dec_t *d) {
    while (d->rd_pos >= d->win_pos) {
        if (d->phase == 2) return -1;
        if (d->phase == 0) {
            if (inf_new_block(d) != 0) return -1;
            d->phase = 1;
            continue;
        }
        int r = inf_block_data(d);
        if (r < 0) return -1;
        if (r == 0) { d->phase = 2; break; }
    }
    if (d->rd_pos >= d->win_pos) return -1;
    return d->win[(d->rd_pos++) & (PNG_WIN_SIZE - 1u)];
}

/* ---------------- PNG layer ---------------- */

static int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

static void expand_row(oguz_png_dec_t *d, const uint8_t *row, uint8_t *out) {
    const uint32_t w = d->w;
    const int ct = d->colortype, bd = d->bitdepth;
    if (ct == 0) { /* gray */
        if (bd == 8) {
            for (uint32_t x = 0; x < w; ++x) { uint8_t v = row[x]; out[x*4+0]=v; out[x*4+1]=v; out[x*4+2]=v; out[x*4+3]=255; }
        } else if (bd == 16) {
            for (uint32_t x = 0; x < w; ++x) { uint8_t v = row[x*2]; out[x*4+0]=v; out[x*4+1]=v; out[x*4+2]=v; out[x*4+3]=255; }
        } else { /* 1/2/4 bit unpack, scale to 0..255 */
            const int maxv = (1 << bd) - 1;
            for (uint32_t x = 0; x < w; ++x) {
                int bit = (int)(x * (uint32_t)bd);
                int shift = 8 - bd - (bit & 7);
                int v = (row[bit >> 3] >> shift) & maxv;
                v = v * 255 / maxv;
                out[x*4+0]=(uint8_t)v; out[x*4+1]=(uint8_t)v; out[x*4+2]=(uint8_t)v; out[x*4+3]=255;
            }
        }
    } else if (ct == 2) { /* RGB */
        if (bd == 8) {
            for (uint32_t x = 0; x < w; ++x) { out[x*4+0]=row[x*3+0]; out[x*4+1]=row[x*3+1]; out[x*4+2]=row[x*3+2]; out[x*4+3]=255; }
        } else {
            for (uint32_t x = 0; x < w; ++x) { out[x*4+0]=row[x*6+0]; out[x*4+1]=row[x*6+2]; out[x*4+2]=row[x*6+4]; out[x*4+3]=255; }
        }
    } else if (ct == 3) { /* palette */
        if (bd == 8) {
            for (uint32_t x = 0; x < w; ++x) { const uint8_t *c = d->palette[row[x]]; out[x*4+0]=c[0]; out[x*4+1]=c[1]; out[x*4+2]=c[2]; out[x*4+3]=255; }
        } else {
            for (uint32_t x = 0; x < w; ++x) {
                int bit = (int)(x * (uint32_t)bd);
                int shift = 8 - bd - (bit & 7);
                const uint8_t *c = d->palette[(row[bit >> 3] >> shift) & ((1 << bd) - 1)];
                out[x*4+0]=c[0]; out[x*4+1]=c[1]; out[x*4+2]=c[2]; out[x*4+3]=255;
            }
        }
    } else if (ct == 4) { /* gray+alpha */
        if (bd == 8) {
            for (uint32_t x = 0; x < w; ++x) { uint8_t v=row[x*2+0]; out[x*4+0]=v; out[x*4+1]=v; out[x*4+2]=v; out[x*4+3]=row[x*2+1]; }
        } else {
            for (uint32_t x = 0; x < w; ++x) { uint8_t v=row[x*4+0]; out[x*4+0]=v; out[x*4+1]=v; out[x*4+2]=v; out[x*4+3]=row[x*4+2]; }
        }
    } else { /* RGBA */
        if (bd == 8) {
            memcpy(out, row, w * 4u);
        } else {
            for (uint32_t x = 0; x < w; ++x) { out[x*4+0]=row[x*8+0]; out[x*4+1]=row[x*8+2]; out[x*4+2]=row[x*8+4]; out[x*4+3]=row[x*8+6]; }
        }
    }
}

oguz_png_dec_t *oguz_png_open(FILE *f) {
    if (!f) return NULL;
    oguz_png_dec_t *d = (oguz_png_dec_t *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->f = f;
    uint8_t sig[8];
    if (fread(sig, 1, 8, f) != 8 || memcmp(sig, "\x89PNG\r\n\x1a\n", 8) != 0) { free(d); return NULL; }
    int have_ihdr = 0, have_idat = 0;
    uint32_t first_idat_len = 0;
    for (int guard = 0; guard < 64 && !have_idat; ++guard) {
        uint8_t hdr[8];
        if (fread(hdr, 1, 8, f) != 8) break;
        uint32_t len = rd_be32(hdr);
        const bool is_ihdr = memcmp(hdr + 4, "IHDR", 4) == 0;
        const bool is_plte = memcmp(hdr + 4, "PLTE", 4) == 0;
        const bool is_idat = memcmp(hdr + 4, "IDAT", 4) == 0;
        const bool is_iend = memcmp(hdr + 4, "IEND", 4) == 0;
        if (is_iend) break;
        if (len > 1u << 20) break;
        if (is_ihdr) {
            uint8_t buf[13];
            if (len != 13 || fread(buf, 1, 13, f) != 13) break;
            d->w = rd_be32(buf);
            d->h = rd_be32(buf + 4);
            d->bitdepth = buf[8];
            d->colortype = buf[9];
            d->interlace = buf[12];
            have_ihdr = 1;
            /* skip CRC */
            if (fseek(f, 4L, SEEK_CUR) != 0) break;
            continue;
        }
        if (is_idat) { have_idat = 1; first_idat_len = len; break; }
        if (is_plte) {
            uint32_t n = len / 3u;
            if (n > 256u) n = 256u;
            for (uint32_t i = 0; i < n; ++i) {
                int c[3];
                for (int k = 0; k < 3; ++k) { int v = fgetc(f); if (v < 0) { c[k]=0; } else c[k]=v; }
                d->palette[i][0] = (uint8_t)c[0];
                d->palette[i][1] = (uint8_t)c[1];
                d->palette[i][2] = (uint8_t)c[2];
            }
            long skip = (long)(len - n * 3u) + 4L;
            if (fseek(f, skip, SEEK_CUR) != 0) break;
            continue;
        }
        if (fseek(f, (long)len + 4L, SEEK_CUR) != 0) break;
    }
    if (!have_ihdr || !have_idat) { free(d); return NULL; }
    if (d->w == 0 || d->h == 0 || d->w > PNG_MAX_DIM || d->h > PNG_MAX_DIM ||
        d->interlace != 0) { free(d); return NULL; }
    switch (d->colortype) {
        case 0: d->channels = 1; break;
        case 2: d->channels = 3; break;
        case 3: d->channels = 1; break;
        case 4: d->channels = 2; break;
        case 6: d->channels = 4; break;
        default: free(d); return NULL;
    }
    if (d->bitdepth != 1 && d->bitdepth != 2 && d->bitdepth != 4 &&
        d->bitdepth != 8 && d->bitdepth != 16) { free(d); return NULL; }
    if (d->colortype != 0 && d->colortype != 3 && d->bitdepth < 8) { free(d); return NULL; }
    d->bpp_f = (d->channels * d->bitdepth + 7) / 8;
    if (d->bpp_f < 1) d->bpp_f = 1;
    /* rowbytes: ceil(w * channels * bitdepth / 8) */
    d->rowbytes = (d->w * (uint32_t)d->channels * (uint32_t)d->bitdepth + 7u) / 8u;
    if (d->rowbytes == 0 || d->rowbytes > PNG_MAX_ROWBYTES) { free(d); return NULL; }
    d->win = (uint8_t *)malloc(PNG_WIN_SIZE);
    d->prev_row = (uint8_t *)calloc(1, d->rowbytes);
    d->cur_row = (uint8_t *)malloc(d->rowbytes);
    if (!d->win || !d->prev_row || !d->cur_row) { oguz_png_close(d); return NULL; }
    /* The header scan used fread/fseek directly and stopped right after
     * the first IDAT header, so the file position is the first IDAT data
     * byte. Seed the chunk source with that chunk's length; subsequent
     * IDAT chunks are chained by src_seek_idat. The zlib header (2 bytes)
     * is consumed through the same source so chunk framing stays exact. */
    d->chunk_left = first_idat_len;
    d->in_len = d->in_pos = 0;
    if (src_chunk_byte(d) < 0 || src_chunk_byte(d) < 0) { oguz_png_close(d); return NULL; }
    return d;
}

void oguz_png_close(oguz_png_dec_t *d) {
    if (!d) return;
    free(d->win);
    free(d->prev_row);
    free(d->cur_row);
    free(d);
}

uint32_t oguz_png_width(const oguz_png_dec_t *d) { return d ? d->w : 0; }
uint32_t oguz_png_height(const oguz_png_dec_t *d) { return d ? d->h : 0; }

int oguz_png_next_row(oguz_png_dec_t *d, uint8_t *rgba_out) {
    if (!d || !rgba_out) return -1;
    if (d->rows_done >= d->h) return 0;
    int filter = png_byte(d);
    if (filter < 0) return -1;
    uint8_t *cur = d->cur_row;
    for (uint32_t i = 0; i < d->rowbytes; ++i) {
        int v = png_byte(d);
        if (v < 0) return -1;
        cur[i] = (uint8_t)v;
    }
    const uint8_t *prev = d->prev_row;
    const int bpp = d->bpp_f;
    switch (filter) {
        case 0: break;
        case 1:
            for (uint32_t i = (uint32_t)bpp; i < d->rowbytes; ++i) cur[i] = (uint8_t)(cur[i] + cur[i - bpp]);
            break;
        case 2:
            for (uint32_t i = 0; i < d->rowbytes; ++i) cur[i] = (uint8_t)(cur[i] + prev[i]);
            break;
        case 3:
            for (uint32_t i = 0; i < d->rowbytes; ++i) {
                int left = i >= (uint32_t)bpp ? cur[i - bpp] : 0;
                cur[i] = (uint8_t)(cur[i] + ((left + prev[i]) >> 1));
            }
            break;
        case 4:
            for (uint32_t i = 0; i < d->rowbytes; ++i) {
                int a = i >= (uint32_t)bpp ? cur[i - bpp] : 0;
                int b = prev[i];
                int c = i >= (uint32_t)bpp ? prev[i - bpp] : 0;
                cur[i] = (uint8_t)(cur[i] + paeth(a, b, c));
            }
            break;
        default: return -1;
    }
    expand_row(d, cur, rgba_out);
    memcpy(d->prev_row, cur, d->rowbytes);
    ++d->rows_done;
    return 1;
}
