#ifndef SHIP_LAB_PANEL_STATE_H
#define SHIP_LAB_PANEL_STATE_H
#include <SDL3/SDL.h>

enum { LAB_GRID = 16, LAB_INPUT = LAB_GRID + 1, LAB_FOLD, LAB_SAMPLES = 65 };

typedef struct {
    SDL_FRect bar, buttons[LAB_FOLD + 1];
    int hover, down;
    SDL_TouchID touch;
    SDL_FingerID finger;
    bool metrics, folded;

    /* Fixed framing for both paths throughout the case, including seeks. */
    unsigned case_number;
    SDL_FRect plot;
    SDL_FPoint path[2][LAB_SAMPLES];
    float cx, cz, zoom;
} LabPanel;
#endif
