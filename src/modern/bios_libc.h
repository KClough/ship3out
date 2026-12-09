#ifndef SHIP_MODERN_BIOS_LIBC_H
#define SHIP_MODERN_BIOS_LIBC_H
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>

typedef struct { uint32_t state, draws; } ShipBiosRandom;
/* Namespaces and explicit RNG ownership keep the host C runtime independent.
 * BIOS characters are bytes, including negative char arguments. */
/* Host-independent PS1 string and byte operations. */
size_t ship_bios_strlen(const char *text);
char *ship_bios_strcpy(char *destination,const char *source);
char *ship_bios_strcat(char *destination,const char *source);
void *ship_bios_memmove(void *destination,const void *source,size_t size);
void *ship_bios_memset(void *destination,int value,size_t size);
int32_t ship_bios_strcmp(const char *left,const char *right);
int32_t ship_bios_strncmp(const char *left,const char *right,size_t size);
int32_t ship_bios_atoi(const char *text);
int32_t ship_bios_toupper(int32_t character);
int32_t ship_bios_rand(ShipBiosRandom *random);
void *ship_bios_memcpy(void *destination,const void *source,size_t size);
/* Game format strings use integer/character/string conversions and percent.
 * l/h are guest modifiers, not host-long arguments; integers remain int32_t.
 * Native %p accepts a real pointer. No host pointer is narrowed to a PS1 word.
 * Unsupported conversions fail rather than producing invented float output. */
int32_t ship_bios_vsprintf(char *destination,const char *format,va_list arguments);
int32_t ship_bios_sprintf(char *destination,const char *format,...);
int32_t ship_bios_printf(FILE *output,const char *format,...);
int32_t ship_bios_puts(FILE *output,const char *text);
#endif
