#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Bounded, allocation-free streaming RSS 2.0 / Atom headline parser.
 * Only <title> and <pubDate>/<updated> inside <item>/<entry> are captured;
 * scripts, images, enclosures and HTML bodies are ignored.
 */
#define OGUZ_RSS_MAX_ITEMS 10
#define OGUZ_RSS_TITLE_BYTES 128
#define OGUZ_RSS_DATE_BYTES 36

typedef struct {
    char title[OGUZ_RSS_TITLE_BYTES];
    char date[OGUZ_RSS_DATE_BYTES];
    /* rc41 hafif bellek profili: iki parser kopyası BSS'te duruyor. */
    char summary[256]; /* rc61: 512->256 — RSS calisma alani kuculur, heap rahatlar */
    char link[128];
} oguz_rss_item_t;

typedef enum {
    OGUZ_XML_TEXT = 0,
    OGUZ_XML_LT,
    OGUZ_XML_TAG_NAME,
    OGUZ_XML_TAG_ATTR,
    OGUZ_XML_TAG_QUOTE,
    OGUZ_XML_BANG,       /* after "<!" */
    OGUZ_XML_COMMENT,
    OGUZ_XML_CDATA_OPEN,
    OGUZ_XML_CDATA,
    OGUZ_XML_PI,
} oguz_xml_state_t;

typedef struct {
    oguz_rss_item_t items[OGUZ_RSS_MAX_ITEMS];
    uint8_t count;
    bool truncated;
    char channel_title[64];

    /* internal streaming state */
    oguz_xml_state_t _state;
    bool _in_item;
    bool _have_item_title;
    bool _have_item_date;
    uint8_t _capture;    /* 0=none, 1=channel title, 2=item title, 3=item date */
    bool _closing;
    char _tag[24];
    uint8_t _tag_len;
    char _open_tag[24];
    char _quote;
    char _bang[8];
    uint8_t _bang_len;
    uint8_t _brackets;   /* trailing ']' count in CDATA / '-' in comment */
    bool _cdata_html;
    bool _in_entity;
    char _entity[12];
    uint8_t _entity_len;
} oguz_rss_parser_t;

void oguz_rss_init(oguz_rss_parser_t *parser);
void oguz_rss_feed(oguz_rss_parser_t *parser, const char *chunk, size_t length);
void oguz_rss_finish(oguz_rss_parser_t *parser);
