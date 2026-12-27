/* Only linked into the comparison host. Use the stock dev save/load and
 * demo cursor, but run a file of commands without FIFO startup races. */
#include "wipe/demo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "r/r_gpu.h"

static unsigned phase, steps, serial;
SDL_Texture *__real_r_gpu_draw(RGpu *, const DecodedScene *, RSample, int, int, int, int, ColourMode, int, int, float);
SDL_Texture * __wrap_r_gpu_draw(RGpu *r, const DecodedScene *s, RSample sample, int w, int h, int factor,
                               int limit, ColourMode color, int width, int height, float horizontal)
{
    phase = s->motion.phase; steps = s->motion.steps; serial = s->field.serial;
    return __real_r_gpu_draw(r,s,sample,w,h,factor,limit,color,width,height,horizontal);
}
bool __real_r_gpu_shot(RGpu *, const char *);
bool __wrap_r_gpu_shot(RGpu *r, const char *path)
{
    fprintf(stderr, "picture %u %u %u %s\n", serial, phase, steps, strrchr(path, '/') + 1);
    return __real_r_gpu_shot(r,path);
}

static unsigned rate;
static bool finishing, finished;
bool __wrap_dev_command(char *line, size_t size)
{
    static FILE *script;
    if (finishing) {
        if (!finished) return false;
        finishing = finished = 0;
    }
    if (!script && !(script = fopen(getenv("BRANCH_SCRIPT"), "r"))) abort();
    while (fgets(line, size, script)) {
        line[strcspn(line, "\n")] = 0;
        if (sscanf(line, "rate %u", &rate) == 1) continue;
        else if (!strcmp(line, "finish")) {
            finishing = 1;
            strcpy(line, "go");
            return true;
        }
        else return true;
    }
    return false;
}

bool __real_demo_over(const Demo *, const DemoCursor *);
bool __wrap_demo_over(const Demo *d, const DemoCursor *c)
{
    bool over = __real_demo_over(d, c);
    if (finishing && over) finished = true;
    return over;
}

/* The divergent timeline gets its entire input stream from G's saved PAL
 * latches. Don't spend the host's field-indexed cursor on substep replies. */
uint32_t __real_demo_pad(const Demo *, DemoCursor *, LinkPhase, uint32_t);
uint32_t __wrap_demo_pad(const Demo *d, DemoCursor *c, LinkPhase phase, uint32_t screen)
{
    return rate ? c->held : __real_demo_pad(d, c, phase, screen);
}

/* Single process-worker transport. During the short restored window the
 * only outgoing messages are race asks, never a boot or a setup payload.
 * Apply the rate here so legacy field recordings work too. */
ssize_t __real_send(int, const void *, size_t, int);
ssize_t __wrap_send(int fd, const void *data, size_t size, int options)
{
    if (!rate || size != sizeof(LinkAsk)) return __real_send(fd, data, size, options);
    LinkAsk ask = *(const LinkAsk *)data;
    ask.race_steps = rate;
    ask.scene_flags |= LINK_SCENE_EARLY_RACE;
    ask.settings.flags &= ~(LINK_SETTINGS_SIM_MASK | LINK_SETTINGS_INPUT_LAG_ORIGINAL);
    ask.settings.flags |= (rate << LINK_SETTINGS_SIM_SHIFT) | LINK_SETTINGS_INPUT_LAG;
    return __real_send(fd, &ask, size, options);
}
