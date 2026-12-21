/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "nfe_cards.h"
#include "nfe_state.h"
#include "card.h"
#include <kernel.h>
#include <libapi.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(CardBlock) == 88, "serialized frontend card row");

/* 800c17c8: the first icon frame and palette in a card file's 256-byte header. */
static void card_icon(CardBlock *slot, ShipFrame *frame, const char *path,
                      int16_t *x, int16_t y, int16_t *clut_y)
{
    uint8_t header[256];
    int fd = psyz_open(path, 1);
    if (fd < 0 || psyz_read(fd, header, sizeof header) != sizeof header) {
        psyz_close(fd);
        return;
    }
    RECT rect = {512, *clut_y, 16, 1};
    slot->clut_x = rect.x;
    slot->clut_y = rect.y;
    ship_frame_upload(frame, &rect, header + 96);
    ++*clut_y;
    const uint8_t u = (uint8_t)*x, v = (uint8_t)y;
    const uint8_t uv[8] = {u, v, u + 16, v, u, v + 16, u + 16, v + 16};
    memcpy(slot->uv, uv, sizeof uv);
    rect = (RECT){512 + *x / 4, y, 4, 16};
    ship_frame_upload(frame, &rect, header + 128);
    *x += 16;
    psyz_close(fd);
}

/* 800c19b0. A full-width PS1 filename has no terminator in DIRENTRY. */
static void card_scan(ShipFrontendCards *cards, ShipFrame *frame, unsigned port)
{
    CardBlock *slots = cards->slots[port];
    ship_frontend_card_clear((uint8_t (*)[88])slots, "EMPTY");
    int16_t x = 0, y = port ? 0x180 : 0x100, clut_y = port ? 0x1c0 : 0x140;
    struct DIRENTRY entry;
    char path[40] = "bu00:*";
    path[2] += port;
    struct DIRENTRY *found = firstfile(path, &entry);
    cards->overflow[port] = 0;
    unsigned count = 0;
    if (!found) {
#ifdef SHIP_PSX
        /* The BIOS already reported the card ready. An empty directory
         * must still count as scanned so the first save can create a file. */
        cards->scanned[port] = 1;
#endif
        return;
    }
    do {
        const long blocks = entry.size / 8192;
        if (entry.size % 8192 || blocks < 1 || blocks > (long)(15 - count)) {
            cards->overflow[port] = 1;
            return;
        }
        char filename[sizeof entry.name + 1] = {0};
        memcpy(filename, entry.name, sizeof entry.name);
        snprintf(path, sizeof path, "bu%u0:%s", port, filename);
        const unsigned first = count;
        const int own = strncmp(entry.name, "BESCES-02845", 12) == 0;
        if (own) {
            memcpy(slots[count].code, entry.name + 12, 8);
            slots[count].code_end = 0;
            slots[count].type = 1;
            strcpy(slots[count].name, filename);
            strcpy(slots[count].text, "W3 ");
            strcat(slots[count].text, (char *)slots[count].code);
        } else {
            card_icon(&slots[count], frame, path, &x, y, &clut_y);
        }
        for (long i = 0; i < blocks; ++i, ++count) {
            CardBlock *slot = &slots[count];
            slot->code[0] = 0;
            slot->type = 1;
            strcpy(slot->text, "USED");
            slot->flag = own && !i ? 4 : 2;
            if (!own || !i) strcpy(slot->name, filename);
            if (i) {
                memcpy(slot->uv, slots[first].uv, sizeof slot->uv);
                slot->clut_x = slots[first].clut_x;
                slot->clut_y = slots[first].clut_y;
            }
        }
    } while (nextfile(&entry));
    cards->scanned[port] = 1;
}

void ship_frontend_card_poll(ShipFrontendCards *cards, ShipFrame *frame, unsigned port, int32_t busy)
{
    int32_t state = 10;
    _card_info(port << 4);
    const int32_t status = ship_frontend_card_wait(cards->software);
    switch (status) {
    case 0:
        state = 0;
        ++cards->polls[port];
        break;
    case 1:
        cards->flags[port] = 0;
        cards->polls[port] = 0;
        break;
    case 2:
        state = 2;
        cards->polls[port] = 0;
        cards->scanned[port] = 0;
        ship_frontend_card_clear((uint8_t (*)[88])cards->slots[port], "EMPTY");
        cards->flags[port] = 0;
        break;
    case 3:
        if (!(busy & 1)) {
            ship_frontend_card_events_clear(cards->hardware);
            _card_clear(port << 4);
            cards->polls[port] = 0;
            ship_frontend_card_wait(cards->hardware);
            ship_frontend_card_events_clear(cards->software);
            _card_load(port << 4);
            switch (ship_frontend_card_load_wait(cards->software)) {
            case 0:
                card_scan(cards, frame, port);
                cards->ready[port] = 0;
                cards->polls[port] = 0;
                break;
            case 1:
            case 2:
                cards->flags[port] = 0;
                cards->polls[port] = 0;
                break;
            case 3:
                cards->ready[port] = 1;
                cards->polls[port] = 0;
                break;
            }
        }
        break;
    }
    unsigned occupied = 0;
    for (unsigned i = 0; i < 15; ++i) occupied += !(cards->slots[port][i].flag & 1);
    if (cards->polls[port] == 1 && occupied == 0) card_scan(cards, frame, port);
    if (cards->previous[port] == 2 && state == 0) card_scan(cards, frame, port);
    if (state == 0 && cards->scanned[port] == 0) card_scan(cards, frame, port);
    cards->previous[port] = state;
    if (cards->overflow[port]) cards->flags[port] = 0;
}
