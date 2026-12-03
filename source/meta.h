#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Song title from a Shoutcast/Icecast metadata block ("StreamTitle='...';").
 * False when the block has no title, so the current one should stay. */
bool icy_title(const char *meta, char *out, size_t n);
