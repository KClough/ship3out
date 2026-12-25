#ifndef SHIP_GAME_FRAME_H
#define SHIP_GAME_FRAME_H
#include "renderer.h"
#include "heap.h"
#include "wipe/link.h"

/* The smallest retail packet is an eight-byte, one-word command. Its native
 * replacement includes both the pointer-sized tag and trailing ABI padding. */
enum { SHIP_FRAME_PACKET_BYTES=(81920/8)*sizeof(DR_TPAGE) };

#ifdef SHIP_PSX
/* One DMA lifetime. Keep the independent cursors and full capacities;
 * track emission and the general packet stream interleave. */
typedef struct {
    uint8_t packets[SHIP_FRAME_PACKET_BYTES];
    POLY_FT4 quads[750];
    POLY_FT3 triangles[190];
} PsxPacketPage;
#endif

typedef struct {
    int16_t kind;
    ShipOrderingTag *draw;
    DISPENV *display;
    RECT *rectangle;
    void *pixels;
} ShipFrameCommand;

typedef struct {
    ShipOrderingTag *ot;
    uint8_t *packets;
    POLY_FT4 *quads;
    POLY_FT3 *triangles;
    uint8_t claimed;
    ShipSkyProjection sky;
} ShipFrameBuffer;

typedef struct {
    ShipFrameBuffer buffers[3];
    DR_STP masks[3];
    ShipFrameCommand commands[8];
    int32_t count,index,head,tail,busy,enabled,fields,period,upload_pending;
    uint32_t nesting;
    uint8_t color[3];
    void (*previous_draw)(void);
    ShipRenderer *renderer;
    int32_t primitive_count,primitive_base;
    bool skip_scene_draw, skip_scene_ui, legacy_checkpoints;
    bool seek_only; /* Empty DMA submission; preserve flip and input timing. */
    bool retain_feedback;
    bool classic_pal; /* Keep the original draw packets even with detached physics. */
    bool fast_menu, menu_flipped, pause_menu;
    bool defer_race_flip; /* Scheduled PAL pictures: show on VBlank without waiting for it */
    bool scheduled_race; /* simulation retires the update independently of the display */
    /* Observation only, for the host's picture comparison: the loading word
     * (retail 80178350) as each display command queued, and that of the
     * picture vblank last flipped to. For R (scene_record.h) the same for
     * the recorded scene, and the PutDispEnv count after that flip. */
    const int32_t *loading;
    uint8_t queued_loading[8],shown_loading;
    bool queued_pause[8], shown_pause;
    uint32_t queued_scene[8],shown_scene,shown_puts;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    struct { unsigned count; LinkMenu menu; } menu_pending, menu_queue[8], menu_shown;
#endif
#ifdef SHIP_PSX
    uint16_t flip_line;
    bool paced, recover;
#endif
} ShipFrame;

/* The SDK and original game are single-machine-thread owners. A bound frame
 * supplies userdata for the SDK's no-argument draw/vblank callback ABI. */
ShipFrame *ship_frame_bind(ShipFrame *frame);
/* Only the bound frame's queue is retired by those callbacks; VRAM uploads
 * queue on it, as retail 800eec80 on the one global queue. */
extern ShipFrame *ship_frame_current;
/* TIM readers always construct descriptors. Only a bound frame also
 * consumes their pixel transfers, synchronously before the bank is freed. */
typedef void (*ShipTextureTransfer)(RECT *rectangle, void *pixels);
extern ShipTextureTransfer ship_texture_transfer;
void ship_frame_enter(ShipFrame *frame);
void ship_frame_leave(ShipFrame *frame);
void ship_frame_init(ShipFrame *frame);
void ship_frame_mask(ShipFrame *frame,int32_t set_while_drawing);
void ship_frame_submit(ShipFrame *frame,DRAWENV *environment);
void ship_frame_complete(void);
void ship_frame_vblank(void);
/* Only a completed fast menu draw may flip ahead of the host's latch. */
void ship_frame_frontend_boundary(ShipFrame *frame);
void ship_frame_flush_race(ShipFrame *frame);
void ship_frame_claim(ShipFrame *frame);
void ship_frame_resize(ShipFrame *frame,heap_blk *heap,int32_t count);
void ship_frame_reset(ShipFrame *frame);
void ship_frame_upload(ShipFrame *frame,RECT *rectangle,void *pixels);
void ship_frame_barrier(ShipFrame *frame,DISPENV *environment);
/* 800eead0: the three submitted colour bytes, retail 0x80173308..0a. */
void ship_frame_color(ShipFrame *frame,uint8_t first,uint8_t second,uint8_t third);
/* 800eeb58: reinstalls the draw callback ship_frame_init replaced. */
void ship_frame_restore_draw(const ShipFrame *frame);
/* 800eeea0: VSync(0) until a displayed frame set enabled (retail
 * 0x80173328), then clears it; both reads/writes are in critical sections. */
void ship_frame_wait(ShipFrame *frame);
/* Materialize a retained scene without advancing game time. */
bool ship_frame_redraw(uint32_t scene, int origin[2]);
#endif
