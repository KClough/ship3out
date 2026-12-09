#ifndef SHIP_GAME_STACK_H
#define SHIP_GAME_STACK_H
#include <stdbool.h>

/* M's game runs on a stack of its own. The machine's thread starts it, then
 * resumes it once a field; the game yields back at each field boundary. Once
 * stopped, the game is never resumed again. */
bool game_stack_start(void (*entry)(void));
void game_stack_resume(void);
void game_stack_yield(void);
void game_stack_stop(void);
#endif
