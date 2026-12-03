#pragma once
/* Meer Radio: tables live in normal memory, no flash access macros needed. */
#define PROGMEM
#define pgm_read_byte(addr) (*(const unsigned char *)(addr))
#define pgm_read_word(addr) (*(const unsigned short *)(addr))
