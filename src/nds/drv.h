#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { DRV_MARK_LOGIC, DRV_MARK_BUILD, DRV_MARK_SUBMIT };
extern const char *drv_stage;
extern uint32_t drv_race_updates, drv_menu_frames;
/* Provided by the platform. */
#if defined(SHIP_DS3D) && !defined(DS_SCRIPTED_INPUT)
#define DRV_LIVE_INPUT
uint16_t drv_live_buttons(bool menu, bool reset);
#else
uint16_t drv_buttons(uint32_t field);
#endif
void drv_field(uint32_t field);
void drv_mark(int mark);
#ifdef SHIP_DS_MENU
void drv_load_menu(void *arena, size_t capacity);
#endif
void drv_menu_frame(void);
void drv_race_start(void);
void drv_race_update(uint32_t update, int started);
void drv_heap_bounds(uintptr_t b[4]);
void drv_heap_usage(unsigned *temp_kib, unsigned *main_kib);
void drv_opened(uint8_t *exe, uint32_t base, uint32_t size);
int drv_run(const char *assets, bool movies);
