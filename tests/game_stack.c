#include <assert.h>
#include "game_stack.h"

static unsigned game_field;

static void run_game(void)
{
    for (unsigned field = 1; ; ++field) {
        game_field = field;
        game_stack_yield();
    }
}

int main(void)
{
    /* Stop while the game is suspended, both on its first yield and on a later one. */
    for (unsigned last = 1; last <= 2; ++last) {
        game_field = 0;
        if (!game_stack_start(run_game)) return 1;
        for (unsigned field = 1; field <= last; ++field) {
            game_stack_resume();
            assert(game_field == field);
        }
        game_stack_stop();
    }
    return 0;
}
