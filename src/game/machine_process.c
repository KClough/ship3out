/* G as a program of its own: the window's child process. */
#include "wipe/machine_g.h"

int main(int argc, char **argv)
{
    return machine_g_main(argc, argv, NULL);
}
