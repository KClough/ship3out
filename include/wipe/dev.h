/* --- a development tool, not part of the game ---------------------------
 *
 * Harness controls for driving a run by hand or from a script, so demos can be
 * recorded without driving blind.  `--dev FIFO` makes the window read
 * commands, one per line, from FIFO (created if missing), and answer them on
 * stdout and in FIFO.out (lines starting "dev: "; tools/dev.sh sends commands
 * and prints their answers):
 *
 *   pause | go               stop or resume the run
 *   step [N]                 run N turns (default 1), then pause
 *   until COND [MAX]         run until COND holds, then pause; at most MAX
 *                            turns (default 100000).  COND is one of
 *                            `frame N`, `race N` (race frame), `screen HEX`,
 *                            `phase N`, `menu` (a race menu is up), `finish`
 *                            (the next completed race: every human racer out
 *                            of it, one having finished), `differ` (a new
 *                            picture or semantic difference)
 *   echo TEXT                answer "dev: TEXT"
 *   pad HEX [FRAMES]         hold HEX on the live pad for FRAMES turns
 *                            (default 1; 0 holds it until the next `pad`)
 *   autopilot on|off         keep port 0's craft on the autopilot pickup:
 *                            each race update its ship holding nothing and
 *                            not on autopilot is given pickup 1, and the live
 *                            pad pulses Circle (fire) every other race frame
 *   warp N                   while on autopilot, port 0's ship moves N track
 *                            sections on at each race update (0 off; 15 max;
 *                            the camera follows only up to 2, see below)
 *   pickup N                 as autopilot, but the pickup is N (1..15; 0
 *                            off): weapons fire on the Circle pulses
 *   unplug MASK              unplug the ports in MASK (bit 0 port 0, bit 1
 *                            port 1) for race frames; 0 plugs them back
 *   rescue on|off            while on, port 0's ship under player control is
 *                            put in the game's own track rescue at each race
 *                            update (as falling off the track does)
 *   view r|m                 solo native with R: switch to Remastered or
 *                            Classic, as the Switch Renderer hotkey does
 *   peek NAME [ENTITY]       the last paired semantic sample's values of the
 *                            rows whose names start with NAME, both sides
 *   status                   one line per machine: frame, phase, screen,
 *                            race frame, race clock, race menu, pad sent
 *   semantic                 the semantic comparison's rows so far
 *   shot [DIR]               write every machine's picture now
 *   save NAME | load NAME    snapshot the run / go back to a snapshot
 *   quit
 *
 * Commands after `step` or `until` wait until it is done, so a script can
 * queue them; an `echo` then says where the script got to.
 *
 * SIGUSR1 stops a running `step` or `until` (staying paused), otherwise
 * toggles pause; SIGUSR2 toggles autopilot.  With `--dev`, a played demo
 * does not end the run: when it is used up the run pauses and takes live
 * input, and `--record` keeps recording, so a recording can be continued
 * from where another one ends.
 *
 * Autopilot is a state write, not input: the demo records it as `dev BITS`
 * lines, applied by both machines at the top of the race update (E: 80123250,
 * after the semantic sample there) while the bit is set.  The bits reach E
 * and G on the same turn: unlike the pad, G is not given them a field late,
 * since nothing polls them.  The Circle pulses are ordinary recorded input.
 * `warp` is the same kind of write while its autopilot runs: the ship's
 * position and section move on and its velocity is zeroed; nothing else is
 * written.  The game's camera re-finds its section only within -2..+3 of its
 * last one each update, so above warp 2 (plus the ship's own motion) it is
 * left behind: the track is culled around one spot and drawn from another.
 * Lap counting follows the track position, so laps count.
 * `rescue` is the same kind of write: the physics step's rescue install
 * (800f04e8): handler 800ef810, flags bit 1, timer 500, thrust 0, the
 * racer's +0x33e to 0x400 and its state (+0x33c) to 2. The rescue then
 * carries the ship back as a fall would.
 * `unplug` is input, not a write: E sets the core's port to no controller,
 * so retail's own pad driver writes the record (status 0xff, id 0), and
 * G's PSY-Z endpoint writes the same two bytes. 80120988 then releases the
 * record, so the control hold (racer +0x30 == 0) opens the controller page:
 * in a race it pauses after the hold count runs out; in the pause menu it
 * replaces the page until the pad is back. Unlike the other bits, G is
 * given it a field late, as it is the pad. E's pad driver notices an empty
 * port some updates after G does, so an unplug while racing pauses the two
 * at different updates; unplug.dmo unplugs inside a START pause, where the
 * race is still.
 *
 * Snapshots: E saves its core (retro_serialize) and its own state; G forks,
 * the child staying parked as the snapshot; the window keeps its machine
 * state and the recording's place.  `save` also writes the recording so far
 * to NAME.dmo, which a later run plays with `--dev` to come back to NAME.  A
 * load stops semantic comparison (its state is not snapshotted); pictures and
 * demo checks continue.
 *
 * To remove it: delete this header, src/dev.c (and its WINDOW_SRCS entry in
 * the Makefile), tools/dev.sh and .omp/tools/ship3out_dev.ts (the agent's
 * tool over it), then every line or block `grep -rn 'dev:' src include`
 * finds, the `dev` fields of LinkAsk/LinkFrame and DemoCursor, and the
 * `--dev` text in README.md and docs/native64-todo.md.
 */
#ifndef WIPE_DEV_H
#define WIPE_DEV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* LinkAsk.dev */
#define DEV_AUTOPILOT 0x1u     /* give port 0's ship pickup 1 at race updates */
#define DEV_RESCUE    0x8u     /* put port 0's player-controlled ship in rescue */
#define DEV_SAVE      0x2u     /* snapshot before running this frame */
#define DEV_LOAD      0x4u     /* restore the snapshot, then run this frame */
#define DEV_SLOT(bits) ((bits) >> 8 & 0xffu)
#define DEV_SLOT_BITS(slot) ((uint32_t)(slot) << 8)
#define DEV_SLOTS 16
#define DEV_WARP(bits) ((bits) >> 4 & 0xfu) /* sections an autopilot update warps on */
#define DEV_WARP_BITS(n) ((uint32_t)(n) << 4)
#define DEV_PICKUP(bits) ((bits) >> 24 & 0xfu) /* `pickup`: what port 0's empty-handed ship gets */
#define DEV_PICKUP_BITS(n) ((uint32_t)(n) << 24)
#define DEV_UNPLUG(port) (0x10000u << (port)) /* the port's controller is out */
#define DEV_UNPLUG_MASK  (DEV_UNPLUG(0) | DEV_UNPLUG(1))

/* Retail's ship record: position, velocity, section, the held pickup and the
 * autopilot countdown; the racer's camera and its section; a section's next
 * and position. */
#define DEV_SHIP_POSITION  0x58u
#define DEV_SHIP_VELOCITY  0x68u
#define DEV_SHIP_SECTION   0xdcu
#define DEV_SHIP_PICKUP    0x15fu
#define DEV_RACERS         0x801910e0u /* Racer[], indexed like the ships */
#define DEV_RACER_BYTES    0x3a4u
#define DEV_RACER_CAMERA   0x368u
#define DEV_CAMERA_SECTION 0x04u
#define DEV_SHIP_AUTOPILOT 0x152u
#define DEV_SECTION_NEXT     0x0cu
#define DEV_SECTION_POSITION 0x10u
#define DEV_PICKUP_AUTOPILOT 1
/* The rescue install's fields and retail's player and rescue handlers. */
#define DEV_SHIP_HANDLER   0xd8u
#define DEV_SHIP_FLAGS     0xe4u
#define DEV_SHIP_TIMER     0x110u
#define DEV_SHIP_THRUST    0x134u
#define DEV_RACER_STATE    0x33cu
#define DEV_RACER_RESCUE   0x33eu
#define DEV_HANDLER_PLAYER 0x80119d50u
#define DEV_HANDLER_RESCUE 0x800ef810u

/* The window's command source.  `dev_listen` creates and opens FIFO and
 * FIFO.out and installs the SIGUSR1/SIGUSR2 handlers. */
bool dev_listen(const char *fifo);
/* The next complete command line, without its newline; false if none. */
bool dev_command(char *line, size_t size);
/* Signals since the last call: bit 0 SIGUSR1, bit 1 SIGUSR2. */
unsigned dev_signals(void);
/* An answer, "dev: " and printf's FORMAT, on stdout and in FIFO.out. */
void dev_say(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* FIFO.out, for longer answers; NULL before `dev_listen`. */
FILE *dev_reply(void);

#endif
