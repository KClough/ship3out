/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_present.h"
#include "ship_abort.h"

void ship_frame_draw(ShipFramePresentation *presentation, int32_t index)
{
    if (!presentation || !presentation->frame) abort();
    DRAWENV *environment;
    if (index == -1) {
        if (!presentation->display) abort();
        environment = &presentation->display->background[presentation->page == 0 ? 0 : 1];
    } else {
        /* Retail indexes this pair with a signed halfword. Only the two
         * backed native DRAWENV owners can be reached here. */
        int32_t page = (int16_t)presentation->page;
        if (index < 0 || (size_t)index >= presentation->racer_count ||
            !presentation->racers || page < 0 || page > 1) abort();
        Racer *racer = &presentation->racers[index];
        const ShipViewport *view = page == 0 ? racer->drawenv_page_0 : racer->drawenv_page_1;
        environment = view ? view->draw : NULL;
        if (!environment) abort();
    }
    ship_frame_submit(presentation->frame, environment);
}
