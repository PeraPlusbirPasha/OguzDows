#include "oguz_textbuf.h"

#include <string.h>

static size_t seq_len(const char *s, size_t remaining) {
    if (!remaining) return 0;
    const unsigned char b = (unsigned char)s[0];
    size_t n = 1;
    if ((b & 0xe0u) == 0xc0u) n = 2;
    else if ((b & 0xf0u) == 0xe0u) n = 3;
    else if ((b & 0xf8u) == 0xf0u) n = 4;
    if (n > remaining) return 1;
    for (size_t i = 1; i < n; ++i) {
        if (((unsigned char)s[i] & 0xc0u) != 0x80u) return 1;
    }
    return n;
}

void oguz_textbuf_init(oguz_textbuf_t *buf, char *storage, size_t capacity) {
    if (!buf) return;
    memset(buf, 0, sizeof(*buf));
    buf->data = storage;
    buf->capacity = storage ? capacity : 0;
    if (storage && capacity) storage[0] = '\0';
}

bool oguz_textbuf_insert(oguz_textbuf_t *buf, const char *utf8) {
    if (!buf || !buf->data || !utf8 || !utf8[0]) return false;
    size_t add = 0;
    while (add < 4 && utf8[add]) ++add;
    if (add == 0 || utf8[add] != '\0' || buf->length + add >= buf->capacity) return false;
    memmove(buf->data + buf->cursor + add, buf->data + buf->cursor, buf->length - buf->cursor + 1);
    memcpy(buf->data + buf->cursor, utf8, add);
    buf->cursor += add;
    buf->length += add;
    return true;
}

bool oguz_textbuf_backspace(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor == 0) return false;
    size_t start = buf->cursor - 1;
    while (start > 0 && ((unsigned char)buf->data[start] & 0xc0u) == 0x80u) --start;
    const size_t removed = buf->cursor - start;
    memmove(buf->data + start, buf->data + buf->cursor, buf->length - buf->cursor + 1);
    buf->cursor = start;
    buf->length -= removed;
    return true;
}

bool oguz_textbuf_delete(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor >= buf->length) return false;
    const size_t n = seq_len(buf->data + buf->cursor, buf->length - buf->cursor);
    memmove(buf->data + buf->cursor, buf->data + buf->cursor + n, buf->length - buf->cursor - n + 1);
    buf->length -= n;
    return true;
}

void oguz_textbuf_left(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor == 0) return;
    size_t pos = buf->cursor - 1;
    while (pos > 0 && ((unsigned char)buf->data[pos] & 0xc0u) == 0x80u) --pos;
    buf->cursor = pos;
}

void oguz_textbuf_right(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor >= buf->length) return;
    buf->cursor += seq_len(buf->data + buf->cursor, buf->length - buf->cursor);
}

void oguz_textbuf_home(oguz_textbuf_t *buf) {
    if (!buf || !buf->data) return;
    while (buf->cursor > 0 && buf->data[buf->cursor - 1] != '\n') oguz_textbuf_left(buf);
}

void oguz_textbuf_end(oguz_textbuf_t *buf) {
    if (!buf || !buf->data) return;
    while (buf->cursor < buf->length && buf->data[buf->cursor] != '\n') oguz_textbuf_right(buf);
}

size_t oguz_textbuf_columns(const oguz_textbuf_t *buf) {
    if (!buf || !buf->data) return 0;
    size_t cols = 0;
    for (size_t i = 0; i < buf->length;) {
        i += seq_len(buf->data + i, buf->length - i);
        ++cols;
    }
    return cols;
}

void oguz_textbuf_render_line(oguz_textbuf_t *buf, size_t width, bool mask,
                              char *out, size_t out_cap, bool *cursor_visible_at_end) {
    if (cursor_visible_at_end) *cursor_visible_at_end = false;
    if (!out || out_cap == 0) return;
    out[0] = '\0';
    if (!buf || !buf->data || width < 2) return;

    size_t line_start = buf->cursor;
    while (line_start > 0 && buf->data[line_start - 1] != '\n') --line_start;
    size_t cursor_col = 0;
    for (size_t i = line_start; i < buf->cursor;) {
        i += seq_len(buf->data + i, buf->length - i);
        ++cursor_col;
    }
    const size_t visible = width - 1; /* keep one column for the cursor */
    if (cursor_col < buf->scroll_col) buf->scroll_col = cursor_col;
    if (cursor_col > buf->scroll_col + visible) buf->scroll_col = cursor_col - visible;

    size_t col = 0, out_len = 0, cursor_pos = (size_t)-1;
    if (cursor_col >= buf->scroll_col && cursor_col <= buf->scroll_col + visible) {
        cursor_pos = 0;
    }
    for (size_t i = line_start; i < buf->length && buf->data[i] != '\n';) {
        const size_t n = seq_len(buf->data + i, buf->length - i);
        if (col >= buf->scroll_col && col < buf->scroll_col + visible) {
            if (mask) {
                if (out_len + 2 < out_cap) out[out_len++] = '*';
            } else {
                for (size_t k = 0; k < n && out_len + 2 < out_cap; ++k) out[out_len++] = buf->data[i + k];
            }
        }
        i += n;
        ++col;
        if (col == cursor_col && cursor_col >= buf->scroll_col && cursor_col <= buf->scroll_col + visible) {
            cursor_pos = out_len;
        }
    }
    out[out_len] = '\0';
    if (cursor_pos != (size_t)-1 && out_len + 1 < out_cap) {
        memmove(out + cursor_pos + 1, out + cursor_pos, out_len - cursor_pos + 1);
        out[cursor_pos] = '_';
    }
    if (cursor_visible_at_end) *cursor_visible_at_end = cursor_col == buf->scroll_col + visible;
}

static size_t advance_cols(const char *data, size_t start, size_t end, size_t want_bytes) {
    size_t pos = start;
    while (pos < end && pos - start < want_bytes) {
        const size_t n = seq_len(data + pos, end - pos);
        if (pos - start + n > want_bytes) break;
        pos += n;
    }
    return pos;
}

void oguz_textbuf_up(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor == 0) return;
    size_t cur_start = buf->cursor;
    while (cur_start > 0 && buf->data[cur_start - 1] != '\n') --cur_start;
    if (cur_start == 0) { buf->cursor = 0; return; }
    const size_t col_bytes = buf->cursor - cur_start;
    const size_t prev_end = cur_start - 1;
    size_t prev_start = prev_end;
    while (prev_start > 0 && buf->data[prev_start - 1] != '\n') --prev_start;
    buf->cursor = advance_cols(buf->data, prev_start, prev_end, col_bytes);
}

void oguz_textbuf_down(oguz_textbuf_t *buf) {
    if (!buf || !buf->data || buf->cursor >= buf->length) return;
    size_t cur_start = buf->cursor;
    while (cur_start > 0 && buf->data[cur_start - 1] != '\n') --cur_start;
    const size_t col_bytes = buf->cursor - cur_start;
    size_t next_start = buf->cursor;
    while (next_start < buf->length && buf->data[next_start] != '\n') ++next_start;
    if (next_start >= buf->length) { buf->cursor = buf->length; return; }
    ++next_start;
    size_t next_end = next_start;
    while (next_end < buf->length && buf->data[next_end] != '\n') ++next_end;
    buf->cursor = advance_cols(buf->data, next_start, next_end, col_bytes);
}
