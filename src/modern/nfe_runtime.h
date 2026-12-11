/* Native frontend owners. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_RUNTIME_H
#define SHIP_MODERN_NFE_RUNTIME_H
#include "nfe_pages.h"
#include "nfe_cards.h"
#include "nfe_save.h"
#include "quad_texture.h"
#include "nfe_draw.h"
#include "records_screen.h"
#include "time_trial.h"
#include "recording_browser.h"

typedef struct {
    ShipFrontendMenuPage *pages; /* 801d1bd4, 44 pages */
    ShipFrontendTextureSlot *packets; /* 801d2820, 512 native texture slots */
    char profile[32];            /* 801d1d28 */
    char classes[3][32], medals[4][32]; /* 80173950, 801739b0 */
    int32_t clock, idle_deadline, attract_deadline; /* 801d281c, 801d38ac/b0 */
    int32_t card_flags, scene_flags, quit, choice; /* 8017be3c, 8017340c, 801757a8/ac */
    int16_t input_mode;          /* 80173abc */
    int8_t menu_input;           /* 801d284c */
    uint32_t menu_tap;
    /* Retail uses main-heap header byte 801eebd0 as a skip-present flag;
     * native has no physical-RAM alias between game state and its heap. */
    uint8_t skip_present;
    bool name_flash; /* flash once on the next menu draw */
    uint8_t card[0x118], controls[108]; /* MainFeLoop local; 801d286c */
    QuadTextureResource *textures[218], *icon; /* 801d3544; 801d1bd0 */
    int16_t texture_base;        /* 801757b8 */
    uint8_t *lines[171];         /* 8017ed88..8017f034 */
    size_t line_count;
    char replay_names[2][64];    /* 801d2798/801d27d8 */
    uint16_t replay_state;       /* 801d281a */
    ShipTrial trial;
    ShipRecordingBrowser recordings;
    int32_t screen, race_mode, menu_counter, link_mode; /* 801757b0, 80175814/10/18 */
    int32_t dialog;              /* 801d1d44 */
    int16_t disconnected[2];     /* resource_state_9b4/9b6 */
    int8_t eliminator_repeat[2]; /* 800c7010: ticks held right and left */
    uint16_t connected;          /* 80175782 */
    ShipFrontendPad pads[2];     /* 801d1d10 */
    /* 80173ab4 attract shown, 80175820 attract phase, 8017581c screen it
     * returns to, 8017580f movie (not demo race) next, 8017580e the demo
     * race's course index. */
    uint8_t attract_shown, attract_phase, attract_movie, attract_course, result_pending, result_class,
        input_active;
    int32_t attract_return;
    int8_t link_selection;       /* Retail aliases CountdownState.link_setup_state at 801d1b48. */
    ShipFrontendCards cards;
    ShipSaveStatus save_status;
    bool save_confirm;
    bool card_auto;              /* native: card loaded at boot, saved on change; no Load/Save row */
    uint8_t quit_prompt;
    bool update_yes;
    uint8_t loaded;              /* 80175b80 */
    int32_t presentation_mode;   /* 801757f0 */
    char player_names[12][9];    /* 80173424 */
    uint8_t movie_state, special_reward, input_pending; /* 80175780, 80175ebc, 80175ce4 */
    int8_t input_latched;        /* 80175ce5 */
    ShipResultNotes notes;       /* 80173410..20 */
    uint16_t fade;               /* 8017577a */
    uint8_t splash_blink[2], link_blink[2]; /* 8017be54/55, 8017be90/91 */
} ShipFrontendRuntime;
#endif
