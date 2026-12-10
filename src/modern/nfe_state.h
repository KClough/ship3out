/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_STATE_H
#define SHIP_MODERN_NFE_STATE_H
#include "game/player_profile.h"
#include "roster_entry.h"
#include "control_map.h"
#include "code_state.h"
#include <stddef.h>

typedef struct {
    int16_t screen, option, link_option, speed, track, challenge_track;
    uint8_t link_status;
} ShipFrontendSelection;
/* 800c05b0/800c066c. Class-one tracks require slots 0..7. */
int32_t ship_frontend_mode(const ShipFrontendSelection *);
int32_t ship_frontend_track(const ShipFrontendSelection *);
/* 800df8a4. CodeState bytes 8..11 must be zero, making retail's by-value
 * memset a no-op. Preserve all code/name bytes except the nine flags. */
void ship_frontend_state_reset(PlayerProfile *, CodeState *, uint8_t flags[16]);
/* 800df694. Only slot -1 writes; reached modes must be 0/1. */
void ship_frontend_records_defaults(PlayerProfile *, uint32_t *color,
                                    const char names[17][9],
                                    const int16_t times[22][4][4], int32_t slot, int32_t mode);
/* 800ce280. Serialized nine-halfword rows; the ninth halfword survives. */
void ship_frontend_controls_pack(uint8_t config[160], const ShipControlMap *);
/* 800c3e7c: preserve the ninth halfword in every control row. */
void ship_frontend_controls_defaults(uint8_t config[160]);
/* 800e0260's line split over NFE.PB's TEXT entry (archive-owned):
 * publishes mapped CR-delimited lines in place; each delimiter needs two
 * bytes. Returns the published line count; unwritten slots survive. */
size_t ship_frontend_text_lines(uint8_t **lines, size_t capacity, uint8_t *text, uint32_t size);
typedef struct {
    uint16_t type, buttons;
    uint8_t retained, axis[3], tail[2];
} ShipFrontendPad;
/* 800c9b94: analog axes precede the highest held button. */
int32_t ship_frontend_pad_button(const ShipFrontendPad *);

/* Scalar menu/resource records retain the serialized NFE layout. */
typedef struct {
    uint8_t retained[0xe4];
    int16_t enabled, value;
} ShipFrontendMenuItem;
typedef struct {
    ShipFrontendMenuItem items[16];
    uint8_t title[0x48];
    int16_t selected;
    uint8_t tail[8];
} ShipFrontendMenuPage;
/* 800dfa1c / 800dfd14. The challenge page takes modes 0..2 (2: prototypes);
 * the class page's reached modes must be 0/1, and class selection must
 * reach an enabled item before passing index zero. */
void ship_frontend_challenge_page(ShipFrontendMenuPage *, const PlayerProfile *, int32_t page, int32_t mode);
void ship_frontend_class_page(ShipFrontendMenuPage *, const PlayerProfile *, int32_t page,
                              int32_t mode, uint8_t link_status);
/* Forty-one pointer-free menu pages, mode 0..2, disjoint menu/profile owners.
 * 80101814 uses exact-one unlock flags; mode 2 accepts either class. */
void ship_frontend_class_availability(ShipFrontendMenuPage *, const PlayerProfile *, int32_t mode);
/* 801015c0 requires the selected class's low byte in 0..3. */
void ship_frontend_record_pages(ShipFrontendMenuPage *, const PlayerProfile *, int32_t mode);
/* 800bf800 opens/enables both four-event banks, in retail order. */
void ship_frontend_card_events_open(uint32_t software[4], uint32_t hardware[4]);
/* 800c0184 / 800c0394: consume the first exact-one event in bank order.
 * 800c0278 uses the same priority during card loading. */
int32_t ship_frontend_card_wait(const uint32_t events[4]);
int32_t ship_frontend_card_load_wait(const uint32_t events[4]);
/* 800d4708: disjoint settings and serialized card records; name <=31 bytes,
 * label <=41 bytes. Unwritten bytes survive. */
void ship_frontend_card_import(RosterEntry *settings, uint8_t card[0x118],
                                const uint8_t *player, const uint8_t *flags, const char *label);
/* 800dfed0: refresh monotonic unlocks and active record slots. Menu storage
 * extends through page 43's selection; profile/menu/flags are disjoint. */
int32_t ship_frontend_unlock_refresh(PlayerProfile *, uint8_t flags[16],
                                    ShipFrontendMenuPage *, const uint8_t *link_status);
/* 800c0220 consumes the four card-event flags, retaining unrelated events. */
void ship_frontend_card_events_clear(const uint32_t events[4]);
/* 800c2bd0: initializes fifteen 88-byte directory rows, retaining other bytes. */
void ship_frontend_card_clear(uint8_t slots[15][88], const char *empty_label);
#endif
