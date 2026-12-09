#include "window.h"
#include <emscripten.h>

EM_JS(unsigned, ship_web_presentation_frame, (void), {
    return Module['presentationFrame']();
});

/* SDL's fullscreenchange handler reports the outcome as window events. */
EM_JS(void, ship_web_set_fullscreen, (int on), {
    const canvas = Module['canvas'];
    if (on && document.fullscreenElement !== canvas) {
        canvas.requestFullscreen().catch(error => err(`fullscreen: ${error.message}`));
    } else if (!on && document.fullscreenElement) {
        document.exitFullscreen().catch(error => err(`fullscreen: ${error.message}`));
    }
});

EM_JS(void, ship_web_resize_canvas, (void), {
    window.dispatchEvent(new Event('resize'));
});

EM_JS(unsigned, ship_web_music_sources, (void), {
    return Module['musicSources']();
});

EM_JS(void, ship_web_choose_music, (void), {
    Module['chooseMusic']();
});

EM_JS(float, ship_web_touch_scale, (void), {
    return Module['touchScale']();
});
