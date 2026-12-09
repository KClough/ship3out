#ifndef SHIP_PSYZ_CARD_H
#define SHIP_PSYZ_CARD_H
#include <stdbool.h>
#include <stddef.h>

/* Memory cards. Both slots start empty: every request to an empty slot (or a
 * multitap card) ends in the timeout events of a console without a card,
 * SwCARD then HwCARD for either port. A slot accepts a raw 128 KiB card image
 * or a directory for legacy demo fixtures. NULL ejects it. */
bool ship_psyz_card_insert(unsigned port, const char *path);
bool ship_psyz_card_present(unsigned port);
/* Atomically replace a complete on-card file. */
bool ship_psyz_card_replace(const char *name, const void *data, size_t size);
/* Replace a complete file, reusing the blocks of the old name in the same slot. */
bool ship_psyz_card_replace_named(const char *name, const char *previous, const void *data, size_t size);

/* Besides libapi.h's card SDK: raw sectors are not stored, only their
 * completion events. File names are "buP0:NAME", NAME at most 20 bytes;
 * firstfile lists in name order, '?' matching one byte and '*' the rest. */
void InitCARD2(long val);
long StartCARD2(void);
/* FCREAT makes a zeroed file of (flags >> 16) 8 KiB blocks. FASYNC reads and
 * writes raise SwCARD EvSpIOE on completion. */
#ifdef _WIN32 /* PSY-Z's own declarations differ there (psyz/system.h) */
int psyz_open(const char *name, int flags, ...);
int psyz_close(int fd);
int psyz_read(int fd, void *buffer, unsigned length);
int psyz_write(int fd, const void *buffer, unsigned length);
#else
int psyz_open(const char *name, int flags);
int psyz_close(int fd);
long psyz_read(long fd, void *buffer, long length);
int psyz_write(int fd, char *buffer, int length);
#endif
#endif
