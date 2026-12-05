#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Safe SD path helpers: forbid traversal, control chars and overlong paths. */
bool oguz_path_is_safe_name(const char *name);
bool oguz_path_join(char *out, size_t out_cap, const char *dir, const char *name);
bool oguz_path_has_ext(const char *name, const char *ext);
void oguz_path_basename(const char *path, char *out, size_t out_cap);
