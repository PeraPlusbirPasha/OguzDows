#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Fixed-capacity UTF-8 text buffer for password entry and local notes.
 * Cursor is a byte index always placed on a UTF-8 codepoint boundary.
 */
typedef struct {
    char *data;
    size_t capacity;   /* includes NUL terminator */
    size_t length;
    size_t cursor;
    size_t scroll_col; /* first visible column in single-line masked inputs */
} oguz_textbuf_t;

void oguz_textbuf_init(oguz_textbuf_t *buf, char *storage, size_t capacity);
bool oguz_textbuf_insert(oguz_textbuf_t *buf, const char *utf8);
bool oguz_textbuf_backspace(oguz_textbuf_t *buf);
bool oguz_textbuf_delete(oguz_textbuf_t *buf);
void oguz_textbuf_left(oguz_textbuf_t *buf);
void oguz_textbuf_right(oguz_textbuf_t *buf);
void oguz_textbuf_home(oguz_textbuf_t *buf);
void oguz_textbuf_end(oguz_textbuf_t *buf);
void oguz_textbuf_up(oguz_textbuf_t *buf);
void oguz_textbuf_down(oguz_textbuf_t *buf);
size_t oguz_textbuf_columns(const oguz_textbuf_t *buf);

/* Render a single-line window of `width` columns (masked with '*' if mask). */
void oguz_textbuf_render_line(oguz_textbuf_t *buf, size_t width, bool mask,
                              char *out, size_t out_cap, bool *cursor_visible_at_end);
