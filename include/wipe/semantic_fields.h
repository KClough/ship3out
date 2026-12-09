/* Field-backed semantic observations. Each row defines one registry entry
 * (src/semantic_registry.c), its wire id (wipe/semantic.h) and the guest
 * extraction (src/semantic_guest.c). The retail layout checks use fixed-width
 * reference types; tests/semantic.c checks registry byte coverage.
 *
 * Owners:
 *   SHIP:   row k of the fifteen Ship rows at *(u32 *)801d7038 (0x16c each)
 *   RACER:  row k of Racer DAT_801910e0[] (0x3a4 each), k < u16 80198628
 *   GLOBAL: one value at a fixed original address
 * Transforms map retail references to canonical identities:
 *   NONE    the value itself
 *   SECTION a Section pointer as its index in the circuit's sections
 *   CODE    a code pointer as the original function entry it names
 * Meaning: ESTABLISHED cites original readers/writers; PROVISIONAL is a
 * name or label still waiting for that evidence.
 *
 * F(id, name, member, offset, type, arity, transform, subsystem, meaning,
 *   components, units, description, evidence) */
#ifndef WIPE_SEMANTIC_FIELDS_H
#define WIPE_SEMANTIC_FIELDS_H

#define SEM_SHIP_FIELDS(F) \
    F(SHIP_PHYSICS_POSITION, "ship[].physics.position", pos, 0x58, S32, 3, NONE, PHYSICS, ESTABLISHED, \
      "x,y,z", "track world units, y down", "a ship's world position as physics integrates it", \
      "800f04e8 (ship_physics.h) integrates velocity into pos; 80132aec places pos on the grid; " \
      "AI 800e2d00 and the chase camera 800e8e14 project it") \
    F(SHIP_PHYSICS_VELOCITY, "ship[].physics.velocity", vel, 0x68, S32, 3, NONE, PHYSICS, ESTABLISHED, \
      "x,y,z", "fixed point; pos gains vel scaled by speed_scale and shifted by physics_shift", \
      "a ship's velocity, integrated into its position each physics step", \
      "800f04e8: acceleration, normal force, lift and drag integrate velocity; speed = (|vel >> 2| << 2) >> 1") \
    F(SHIP_PHYSICS_ORIENTATION, "ship[].physics.orientation", angle, 0x11e, S16, 3, NONE, PHYSICS, ESTABLISHED, \
      "angle0_heading,angle1_pitch,angle2_roll", "PS1 angle units, 4096 per turn, folded by 8014b6c0", \
      "a ship's physics angles: heading turned by the airbrakes, pitch fed by the nose probe, roll", \
      "800f04e8 steps the angles by rate and folds them; the airbrakes turn angle[0]; rate[1] follows the " \
      "nose probe and angle[1] stays at least -700; rate[2] carries the roll") \
    F(SHIP_PHYSICS_ANGULAR_RATE, "ship[].physics.angular_rate", rate, 0x124, S16, 3, NONE, PHYSICS, ESTABLISHED, \
      "rate0_heading,rate1_pitch,rate2_roll", "angle units per physics step", \
      "the per-step change applied to each physics angle", \
      "800f04e8: the airbrake yaw feeds rate[0], the nose probe rate[1], the roll rate[2]; the final " \
      "block damps all three") \
    F(SHIP_PHYSICS_ACCELERATION, "ship[].physics.acceleration", acc, 0x78, S32, 3, NONE, PHYSICS, ESTABLISHED, \
      "x,y,z", "fixed point, integrated into velocity", "the step's acceleration", \
      "800f04e8: acceleration response, normal force and lift build acc; the final block damps it") \
    F(SHIP_PHYSICS_THRUST, "ship[].physics.thrust", thrust, 0x88, S32, 3, NONE, PHYSICS, ESTABLISHED, \
      "x,y,z", "fixed point", "engine thrust along the heading", \
      "800f04e8: thrust = (thrust_scalar * dir * k) >> 6, k from the boost countdown") \
    F(SHIP_PHYSICS_HEADING, "ship[].physics.heading", dir, 0x28, S32, 3, NONE, PHYSICS, ESTABLISHED, \
      "x,y,z", "unit vector, 4096 = 1", "the direction thrust acts along", \
      "800f04e8 multiplies thrust by dir; ShipDirection overlays dir and the next word as a VECTOR") \
    F(SHIP_PHYSICS_SPEED, "ship[].physics.speed", speed, 0x132, U16, 1, NONE, PHYSICS, ESTABLISHED, \
      "speed", "(|vel >> 2| << 2) >> 1, wrapped to 16 bits", \
      "the stored gameplay speed: not recomputed from velocity by the comparison", \
      "800f04e8 stores length >> 1 unless unknown_152 is set; HUD and AI read it") \
    F(SHIP_PHYSICS_THRUST_SCALAR, "ship[].physics.thrust_scalar", thrust_scalar, 0x134, S16, 1, NONE, PHYSICS, \
      ESTABLISHED, "thrust_scalar", "engine power", "the throttle the thrust scales with", \
      "800f04e8 thrust; the rescue install and the final block clear it") \
    F(SHIP_PHYSICS_MASS, "ship[].physics.mass", mass, 0x12c, S16, 1, NONE, PHYSICS, ESTABLISHED, "mass", \
      "divisor", "the mass the acceleration divides by", "800f04e8 divides by mass (break 7 guarded)") \
    F(SHIP_PHYSICS_YAW_BIAS, "ship[].physics.yaw_bias", yaw_bias, 0x12a, S16, 1, NONE, PHYSICS, PROVISIONAL, \
      "yaw_bias", "angle units", "a heading bias", "name only") \
    F(SHIP_PHYSICS_BOOST_COUNTDOWN, "ship[].physics.boost_countdown", ship_class, 0x138, S16, 1, NONE, PHYSICS, \
      ESTABLISHED, "countdown", "updates, 0..9", "the boost countdown that picks the thrust factor", \
      "only 80119d50 (sets 9, decrements) and 80132aec (zero) write the halfword; 800f04e8 takes k = 1, 3 " \
      "or 6 from it (the header names it ship_class)") \
    F(SHIP_RACE_SECTION, "ship[].race.section", section, 0xdc, U32, 1, SECTION, RACE, ESTABLISHED, \
      "section_index", "index into the circuit's sections", "the track section the ship is in", \
      "80132aec installs it; 800f04e8 reads its faces and flags; progress follows next/prev") \
    F(SHIP_RACE_LAST_SECTION, "ship[].race.last_section", last_section, 0xe0, U32, 1, SECTION, RACE, \
      ESTABLISHED, "section_index", "index into the circuit's sections", "the section before the current one", \
      "80132aec installs it; the jump replay in 800f04e8 compares prev and next") \
    F(SHIP_RACE_LAP_SLOT, "ship[].race.lap_slot", lap_slot, 0x158, S16, 1, NONE, RACE, ESTABLISHED, \
      "lap_slot", "signed lap position", "where along the lap the ship is", \
      "80132aec sets the signed lap position; 800f04e8's lift ramps read it") \
    F(SHIP_CONTROL_HANDLER, "ship[].control.handler", handler, 0xd8, U32, 1, CODE, CONTROL, ESTABLISHED, \
      "function", "original function entry", "the ship's per-update handler: start, player, AI or rescue", \
      "801196cc installs player/AI on expiry; 800f04e8 installs rescue 800ef810") \
    F(SHIP_STATE_FLAGS, "ship[].state.flags", flags, 0xe4, U32, 1, NONE, RACE, ESTABLISHED, "flags", \
      "bit set", "ship flags: 0x10 off track, 0x20 pad contact, 0x40 human, 2 jump, 8 replay", \
      "800f04e8 sets and tests 0x10/0x20/8; 8012268c tests 0x40") \
    F(SHIP_STATE_FLAGS_EC, "ship[].state.flags_ec", flags_ec, 0xec, U32, 1, NONE, WEAPONS, ESTABLISHED, \
      "flags", "bit set", "status flags: 0x10000 shield, 0x20000 pickup 11", \
      "8015baa4/8015bb58 set and clear 0x10000, 8015300c/801531b4 0x20000; 80132f38 overwrites the primary's") \
    F(SHIP_STATE_TIMER, "ship[].state.timer", timer, 0x110, S32, 1, NONE, RACE, ESTABLISHED, "timer", \
      "updates", "the handler's timer, e.g. 500 for a rescue", "800f04e8's rescue install sets 500") \
    F(SHIP_STATE_ACTIVE, "ship[].state.active", active, 0x167, U8, 1, NONE, PHYSICS, ESTABLISHED, "active", \
      "0 or 1", "whether the ship is grounded close to the track", \
      "800f04e8: a dist below 30 sets active, else motion damps and active clears") \
    F(SHIP_RACE_BOOST, "ship[].race.boost", boost, 0x14c, S16, 1, NONE, RACE, PROVISIONAL, "boost", \
      "speed units", "grid boost", "801337fc computes the initial boost; other readers not audited") \
    F(SHIP_RACE_SPEED_ADD, "ship[].race.speed_add", speed_add, 0x148, U16, 1, NONE, RACE, PROVISIONAL, \
      "speed_add", "speed units", "per-ship speed addition", "80132f38 adds first-two-slot speeds") \
    F(SHIP_RACE_SPEED_CAP, "ship[].race.speed_cap", speed_cap, 0x14a, U16, 1, NONE, RACE, PROVISIONAL, \
      "speed_cap", "speed units", "per-ship speed cap", "80132f38 class speed tuning") \
    F(SHIP_RACE_GRID_SLOT, "ship[].race.grid_slot", grid_slot, 0x11c, S16, 1, NONE, RACE, ESTABLISHED, \
      "grid_slot", "grid position", "the starting grid slot", "80132aec/80132f38 grid placement") \
    F(SHIP_RACE_CLASS, "ship[].race.class", cls, 0x15d, U8, 1, NONE, RACE, PROVISIONAL, "class", "class id", \
      "the ship's class", "80132f38 reads classes below eight") \
    F(SHIP_WEAPONS_PICKUP, "ship[].weapons.pickup", pickup, 0x15f, U8, 1, NONE, WEAPONS, PROVISIONAL, \
      "pickup", "pickup id", "the held pickup", "name only") \
    F(SHIP_WEAPONS_TARGET, "ship[].weapons.target", target, 0x162, S8, 2, NONE, WEAPONS, PROVISIONAL, \
      "target0,target1", "ship slots", "weapon targets", "name only") \
    F(SHIP_STATE_PHASE0, "ship[].state.phase0", phase0, 0x118, S32, 1, NONE, RACE, PROVISIONAL, "phase0", "", \
      "an unnamed phase word", "name only") \
    F(SHIP_MODEL_ORIGIN, "ship[].model.origin", origin, 0x00, S16, 4, NONE, ANIMATION, PROVISIONAL, \
      "x,y,z,pad", "model units", "model origin", "name only") \
    F(SHIP_MODEL_BOUNDS, "ship[].model.bounds", bounds, 0x08, S16, 8, NONE, ANIMATION, PROVISIONAL, \
      "min_x,min_y,min_z,min_pad,max_x,max_y,max_z,max_pad", "model units", "model bounds", "name only") \
    F(SHIP_UNKNOWN_18, "ship[].unknown_18", trail_center_bytes, 0x18, U32, 4, NONE, PHYSICS, PROVISIONAL, "w0,w1,w2,w3", \
      "", "unnamed words", "not audited") \
    F(SHIP_UNKNOWN_34, "ship[].unknown_34", dir_pad, 0x34, U32, 1, NONE, PHYSICS, PROVISIONAL, "w", "", \
      "the word after dir, read with it as ShipDirection's VECTOR pad", "not audited") \
    F(SHIP_UNKNOWN_38, "ship[].unknown_38", lateral_x, 0x38, S32, 3, NONE, PHYSICS, PROVISIONAL, \
      "unknown_38,unknown_3c,unknown_40", "", "unnamed words", "not audited") \
    F(SHIP_UNKNOWN_44, "ship[].unknown_44", lateral_axis_pad, 0x44, U32, 1, NONE, PHYSICS, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(SHIP_UNKNOWN_48, "ship[].unknown_48", up_axis, 0x48, S32, 3, NONE, PHYSICS, PROVISIONAL, "x,y,z", "", \
      "unnamed vector", "not audited") \
    F(SHIP_UNKNOWN_54, "ship[].unknown_54", up_axis_pad, 0x54, U32, 1, NONE, PHYSICS, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(SHIP_POSITION_PAD, "ship[].physics.position_pad", pos.pad, 0x64, U32, 1, NONE, PHYSICS, PROVISIONAL, "pad", \
      "", "pos's VECTOR pad word", "80132aec placement retains vector pads; readers not audited") \
    F(SHIP_VELOCITY_PAD, "ship[].physics.velocity_pad", vel.pad, 0x74, U32, 1, NONE, PHYSICS, PROVISIONAL, "pad", \
      "", "vel's VECTOR pad word", "readers not audited") \
    F(SHIP_UNKNOWN_84, "ship[].unknown_84", unknown_84, 0x84, S32, 1, NONE, PHYSICS, PROVISIONAL, "w", "", \
      "the word after acc", "not audited") \
    F(SHIP_UNKNOWN_94, "ship[].unknown_94", unknown_94, 0x94, U32, 17, NONE, PHYSICS, PROVISIONAL, \
      "w0,w1,w2,w3,w4,w5,w6,w7,w8,w9,w10,w11,w12,w13,w14,w15,w16", "", "unnamed block before handler", \
      "not audited") \
    F(SHIP_UNKNOWN_E8, "ship[].unknown_e8", hud_warning_draw_count, 0xe8, U32, 1, NONE, RACE, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(SHIP_RACE_PROGRESS, "ship[].race.progress", race_progress, 0xf0, S32, 1, NONE, RACE, ESTABLISHED, \
      "progress", "route steps", "how far along the route the ship is: places order by it first", \
      "race placement (race_place.c, under 8010e078) counts ships with greater progress ahead and breaks " \
      "equal progress by the distance into the section") \
    F(SHIP_RACE_CAMERA_DISTANCE, "ship[].race.camera_distance", camera_distance_sq, 0xf4, S32, 1, NONE, RACE, ESTABLISHED, \
      "squared_distance", "scaled GTE squared-distance units; 0x895440 when the x/y range guard fails", \
      "the viewing racer's camera distance used for near/far selection and engine proximity", \
      "801306e8 computes it from camera-relative coordinates; 801303d0 selects the two nearest engine sounds") \
    F(SHIP_RACE_LAP_TIMES, "ship[].race.lap_times", lap_times, 0xf8, S32, 5, NONE, RACE, ESTABLISHED, \
      "lap1,lap2,lap3,lap4,lap5", "race clock units", "each completed lap's time", \
      "the finish summary 80126e94 prints unknown_f8[lap] per lap; the HUD lap list reads the same words " \
      "(hud_lap_times.c)") \
    F(SHIP_UNKNOWN_10C, "ship[].unknown_10c", completed_lap_time, 0x10c, S32, 1, NONE, RACE, PROVISIONAL, "w", "", \
      "a word placement retains with nonzero resource flags", "80132aec retains it") \
    F(SHIP_RACE_TIME, "ship[].race.time", race_time, 0x114, S32, 1, NONE, RACE, ESTABLISHED, "time", \
      "race clock units", "the ship's total race time", \
      "80126e94 prints it as the total; the race timer HUD (hud_race_timer.c) shows it, clamped at 0") \
    F(SHIP_UNKNOWN_12E, "ship[].unknown_12e", left_airbrake, 0x12e, S16, 2, NONE, PHYSICS, PROVISIONAL, \
      "unknown_12e,unknown_130", "", "unnamed halfwords", "not audited") \
    F(SHIP_UNKNOWN_136, "ship[].unknown_136", base_max_thrust, 0x136, S16, 1, NONE, PHYSICS, PROVISIONAL, "h", "", \
      "unnamed halfword", "not audited") \
    F(SHIP_UNKNOWN_13A, "ship[].unknown_13a", skip_ground_angles, 0x13a, S16, 5, NONE, PHYSICS, PROVISIONAL, \
      "unknown_13a,unknown_13c,unknown_13e,unknown_140,unknown_142", "", \
      "halfwords: unknown_13a stops the pitch climb; unknown_140 feeds drag", \
      "800f04e8 reads unknown_13a and unknown_140; the rest not audited") \
    F(SHIP_UNKNOWN_144, "ship[].unknown_144", track_lateral_offset_bytes, 0x144, U8, 2, NONE, PHYSICS, PROVISIONAL, "b0,b1", "", \
      "unnamed bytes", "not audited") \
    F(SHIP_UNKNOWN_146, "ship[].unknown_146", update_displacement, 0x146, S16, 1, NONE, PHYSICS, PROVISIONAL, "h", "", \
      "unnamed halfword", "not audited") \
    F(SHIP_UNKNOWN_14E, "ship[].unknown_14e", previous_lap_position, 0x14e, S16, 5, NONE, PHYSICS, PROVISIONAL, \
      "unknown_14e,unknown_150,unknown_152,unknown_154,unknown_156", "", \
      "halfwords: unknown_152 stops the speed store", "800f04e8 reads unknown_152; the rest not audited") \
    F(SHIP_RACE_VIEW_MASK, "ship[].race.view_mask", view_mask, 0x15b, U8, 2, NONE, RACE, ESTABLISHED, \
      "view_mask,unknown_15c", "visible bits 0x01/0x10, full-detail bits 0x02/0x20; second byte unresolved", \
      "per-view ship visibility and detail mask; the capture also retains the adjacent unknown byte", \
      "801306e8 sets the mask from section visibility and distance; 801303d0 tests it before queueing a ship") \
    F(SHIP_UNKNOWN_15E, "ship[].unknown_15e", grid_participant, 0x15e, U8, 1, NONE, RACE, PROVISIONAL, "b", "", \
      "unnamed byte", "not audited") \
    F(SHIP_UNKNOWN_160, "ship[].unknown_160", last_rolled_pickup, 0x160, U8, 2, NONE, WEAPONS, PROVISIONAL, \
      "last_rolled_pickup,pickup_trigger_down_held", "pickup ID, held flag", \
      "last pickup roll and D-pad Down sampled on a pickup trigger; no gameplay reader found for the flag", \
      "80154660, 801548dc and 80156f74 reject repeat rolls; 8011c3a4 stores held bit 0x40 before the firing gate") \
    F(SHIP_UNKNOWN_164, "ship[].unknown_164", unknown_164, 0x164, S8, 1, NONE, RACE, PROVISIONAL, "b", "", \
      "unnamed byte", "not audited") \
    F(SHIP_RACE_LAP, "ship[].race.lap", lap_number, 0x165, S8, 1, NONE, RACE, ESTABLISHED, "lap", \
      "lap number, 0 before the first", "the lap the ship is on", \
      "the HUD prints it against the race's laps and indexes lap_times by lap - 2 for the last lap " \
      "(hud_lap_times.c); AI compares it with the finish lap (ai_control.c); 8012714c shows 1 for 0") \
    F(SHIP_UNKNOWN_166, "ship[].unknown_166", backward_crossing_debt, 0x166, U8, 1, NONE, RACE, PROVISIONAL, "b", "", \
      "unnamed byte", "not audited") \
    F(SHIP_UNKNOWN_168, "ship[].unknown_168", hover_force_coefficient, 0x168, S8, 1, NONE, PHYSICS, PROVISIONAL, "b", "", \
      "a byte the normal force reads; a type-zero racer's wreck count above 32 clears it", \
      "800f04e8 reads and clears it") \
    F(SHIP_UNKNOWN_169, "ship[].unknown_169", unknown_169, 0x169, U8, 3, NONE, RACE, PROVISIONAL, "b0,b1,b2", "", \
      "trailing bytes", "not audited")

/* One row per Racer byte range, in offset order: together with the ten
 * pointer words the audit lists (they need a canonical identity for what
 * they point at), the rows tile the row; check-semantic proves it. The two
 * recording blocks follow recording.h (Recording at +0x118 and +0x204). */
#define REC_NOTE "recording.h names it; the recorder and player (racer_recording.h) are not yet audited field by field"
#define SEM_RACER_GUEST_RECORDING(F, id, name, guest, native, ...) F(id, name, guest, __VA_ARGS__)
#define SEM_RACER_FIELDS(F) SEM_RACER_FIELDS_WITH_RECORDING(F, SEM_RACER_GUEST_RECORDING)
#define SEM_RACER_FIELDS_WITH_RECORDING(F, RECORDING_MEMBER) \
    F(RACER_RESET_A_REF, "racer[].reset_a.reference", engine_trail_bank, 0x4c, U32, 1, REFERENCE, RACE, ESTABLISHED, "owner_row", "registered owner/row identity", "reset_a owner reference", "racer.h; registered pool is followed from this pointer") \
    F(RACER_RESET_B_REF, "racer[].reset_b.reference", wingtip_trail_0, 0x50, U32, 1, REFERENCE, RACE, ESTABLISHED, "owner_row", "registered owner/row identity", "reset_b owner reference", "racer.h; registered pool is followed from this pointer") \
    F(RACER_RESET_C_REF, "racer[].reset_c.reference", wingtip_trail_1, 0x54, U32, 1, REFERENCE, RACE, ESTABLISHED, "owner_row", "registered owner/row identity", "reset_c owner reference", "racer.h; registered pool is followed from this pointer") \
    F(RACER_DRAWENV_A_REF, "racer[].drawenv_a.reference", drawenv_page_0, 0xe4, U32, 1, REFERENCE, RACE, ESTABLISHED, "owner_row", "registered owner/row identity", "drawenv_a owner reference", "racer.h; registered pool is followed from this pointer") \
    F(RACER_DRAWENV_B_REF, "racer[].drawenv_b.reference", drawenv_page_1, 0xe8, U32, 1, REFERENCE, RACE, ESTABLISHED, "owner_row", "registered owner/row identity", "drawenv_b owner reference", "racer.h; registered pool is followed from this pointer") \
    F(RACER_CAMERA_REF, "racer[].camera.reference", camera, 0x368, U32, 1, REFERENCE, CAMERA, ESTABLISHED, \
      "owner_row", "registered owner/row identity", "the racer camera reference", "racers_allocate.c") \
    F(RACER_TRANSFORM_REF, "racer[].camera.transform_reference", camera_transform, 0x36c, U32, 1, REFERENCE, CAMERA, ESTABLISHED, \
      "owner_row", "registered owner/row identity", "the racer rotation transform reference", "racers_allocate.c aliases this to camera.object.rotation") \
    F(RACER_UNKNOWN_00, "racer[].unknown_00", control_type, 0x00, U8, 1, NONE, RACE, PROVISIONAL, "b", "", \
      "the row's first byte", "not audited") \
    F(RACER_SHIP, "racer[].ship", ship_index, 0x01, U8, 1, NONE, RACE, ESTABLISHED, "ship_slot", "ship slot", \
      "the ship the racer drives", "801344f8/80134330 index ships by it; 800f04e8 aborts above 14") \
    F(RACER_UNKNOWN_02, "racer[].unknown_02", local_view_slot, 0x02, U8, 3, NONE, RACE, PROVISIONAL, \
      "unknown_02,unknown_03,unknown_04", "", "unnamed bytes", "not audited") \
    F(RACER_UNKNOWN_08, "racer[].unknown_08", visibility_override, 0x08, U32, 1, NONE, CONTROL, PROVISIONAL, "w", "", \
      "the word before the decoded controls", "not audited") \
    F(RACER_CONTROL_DECODED, "racer[].control.decoded", flags_0c, 0x0c, U32, 3, NONE, CONTROL, ESTABLISHED, \
      "flags,word4,word8", "decoded control bits", "the controls decoded from the pad for this update", \
      "input_state.h: Racer bytes 0x0c..0x1b are the ControlState 8011aba8 latches and 8011ac04 decodes") \
    F(RACER_CONTROL_KIND, "racer[].control.kind", control_kind, 0x18, U8, 4, NONE, CONTROL, ESTABLISHED, \
      "kind,b1,b2,b3", "0 none, 1 digital, 2 NeGcon, 3 analog", "the decoded pad kind and its bytes", \
      "ControlState.kind; 801344f8 forces kind 1 with force_input") \
    F(RACER_UNKNOWN_1C, "racer[].unknown_1c", recording_suppressed_actions, 0x1c, U32, 1, NONE, CONTROL, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_UNKNOWN_20, "racer[].unknown_20", pad_sample, 0x20, U8, 10, NONE, CONTROL, PROVISIONAL, \
      "bytes 0x20..0x29", "", "unnamed bytes", "not audited") \
    F(RACER_UNKNOWN_2A, "racer[].unknown_2a", held_pad_buttons, 0x2a, U16, 4, NONE, CONTROL, PROVISIONAL, \
      "unknown_2a,unknown_2c,unknown_2e,unknown_30", "", "unnamed halfwords", "not audited") \
    F(RACER_UNKNOWN_32, "racer[].unknown_32", missing_pad_timer, 0x32, S16, 1, NONE, CONTROL, PROVISIONAL, "h", "", \
      "unnamed halfword", "not audited") \
    F(RACER_FEEDBACK, "racer[].control.feedback", unknown_34, 0x34, U8, 24, NONE, CONTROL, PROVISIONAL, \
      "bytes 0x34..0x4b", "", "the pad feedback (vibration) state", \
      "M types these bytes as ShipRacerFeedback (racer_feedback.h); not audited field by field") \
    F(RACER_RACE_DESTROYED, "racer[].race.destroyed", destroyed, 0x58, U8, 1, NONE, RACE, PROVISIONAL, \
      "destroyed", "", "the racer's out-of-race state", \
      "placement counts a racer with destroyed 1 or 5 ahead and skips any nonzero one (race_place.c)") \
    F(RACER_RACE_PLACE, "racer[].race.place", place, 0x59, U8, 1, NONE, RACE, ESTABLISHED, "place", \
      "race position, 1 first", "the racer's place", "the finish summary 80126e94 prints it as the place") \
    F(RACER_UNKNOWN_D4, "racer[].unknown_d4", unknown_d4, 0xd4, S32, 1, NONE, RACE, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_UNKNOWN_DC, "racer[].unknown_dc", unknown_dc, 0xdc, U8, 1, NONE, RACE, PROVISIONAL, "b", "", \
      "unnamed byte", "not audited") \
    F(RACER_UNKNOWN_E0, "racer[].unknown_e0", unknown_e0, 0xe0, S32, 1, NONE, RACE, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_UNKNOWN_EC, "racer[].unknown_ec", geom_offset_x, 0xec, S32, 3, NONE, RACE, PROVISIONAL, \
      "unknown_ec,unknown_f0,unknown_f4", "", "unnamed words", "not audited") \
    F(RACER_HUD_RIVAL_ARROW, "racer[].hud.rival_arrow", rival_arrow_frame, 0xf8, S32, 3, NONE, HUD, ESTABLISHED, \
      "shown,wanted,steps", "arrow frame 0..14, -1 none; updates", \
      "the rival arrow: the frame shown, the frame wanted and the updates since the shown frame stepped", \
      "ship_hud_rival_arrow (hud_rival_arrow.c) sets wanted, steps shown toward it every second update") \
    F(RACER_UNKNOWN_104, "racer[].unknown_104", unknown_104, 0x104, S32, 1, NONE, HUD, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_HUD_ROUTE_ICON, "racer[].hud.route_icon", route_icon_running, 0x108, S32, 4, NONE, HUD, ESTABLISHED, \
      "running,closing,substep,phase", "flag, flag, updates, icon phase 0..20", \
      "the route icon's animation: whether it runs, its direction, and its phase", \
      "hud_route_icon.c steps phase by +-1 while running and stops at 20 (then closing) and 0") \
    RECORDING_MEMBER(F, RACER_RECORDING_HEADER, "racer[].recording.header", unknown_118, recording.rng_seed, 0x118, U32, 2, NONE, CONTROL, \
      PROVISIONAL, "unknown_00,unknown_04", "", "the local recording's first words", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_CURSOR, "racer[].recording.cursor", unknown_120, recording.cursor, 0x120, S32, 2, NONE, CONTROL, \
      PROVISIONAL, "cursor,last_cursor", "bits", "the local recording's bit cursors", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_STATE, "racer[].recording.state", unknown_128, recording.mode, 0x128, U16, 3, NONE, CONTROL, \
      PROVISIONAL, "unknown_10,stopped,unknown_14", "", "the local recording's halfwords; stopped at +0x12a", \
      REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_BYTES, "racer[].recording.bytes", unknown_12e, recording.previous_pitch_axis, 0x12e, U8, 10, NONE, CONTROL, \
      PROVISIONAL, "unknown_16..unknown_1c,racer_count,unknown_1e_0,unknown_1e_1", "", \
      "the local recording's bytes; racer_count at +0x135", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_CLOCK, "racer[].recording.clock", recording_clock, recording.clock, 0x138, S32, 1, NONE, CONTROL, \
      PROVISIONAL, "clock", "", "the local recording's clock", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_ROSTER, "racer[].recording.roster", unknown_13c, recording.classes, 0x13c, U8, 30, NONE, CONTROL, \
      PROVISIONAL, "classes[15],ships[15]", "", "the recorded ship classes and ships", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_MODES, "racer[].recording.modes", recording_modes, recording.modes, 0x15a, U8, 32, NONE, CONTROL, \
      PROVISIONAL, "modes[0..31]", "", "the recorded modes", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_MODES_TAIL, "racer[].recording.modes_tail", recording_modes[0x20], recording.modes[0x20], 0x17a, U8, 2, NONE, \
      CONTROL, PROVISIONAL, "modes[32],modes[33]", "", "the recorded modes' last two", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_OFFSETS, "racer[].recording.offsets", recording_offsets, recording.offsets, 0x17c, S32, 32, NONE, CONTROL, \
      PROVISIONAL, "offsets[0..31]", "bits", "the recording's slot offsets", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_RECORDING_EXTRA, "racer[].recording.extra", recording_extra, recording.extra, 0x1fc, U8, 4, NONE, CONTROL, \
      PROVISIONAL, "extra,unknown_e5_0..2", "", "the recording's extra flag and padding bytes", \
      "racer_recording.h: mode 2 with the extra-axis flag set records target_19") \
    RECORDING_MEMBER(F, RACER_REMOTE_HEADER, "racer[].remote.header", unknown_204, remote.rng_seed, 0x204, U32, 2, NONE, CONTROL, PROVISIONAL, \
      "unknown_00,unknown_04", "", "the remote recording's first words", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_CURSOR, "racer[].remote.cursor", unknown_20c, remote.cursor, 0x20c, S32, 2, NONE, CONTROL, PROVISIONAL, \
      "cursor,last_cursor", "bits", "the remote recording's bit cursors", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_STATE, "racer[].remote.state", unknown_214, remote.mode, 0x214, U16, 3, NONE, CONTROL, PROVISIONAL, \
      "unknown_10,stopped,unknown_14", "", "the remote recording's halfwords", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_BYTES, "racer[].remote.bytes", unknown_21a, remote.previous_pitch_axis, 0x21a, U8, 10, NONE, CONTROL, PROVISIONAL, \
      "unknown_16,remote_previous_steer_axis,remote_previous_action_5_axis,unknown_19..unknown_1c,racer_count,unknown_1e_0,unknown_1e_1", "", \
      "the remote recording's bytes; the axis histories feed the target racer's decoded controls", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_CLOCK, "racer[].remote.clock", unknown_21e[6], remote.clock, 0x224, S32, 1, NONE, CONTROL, PROVISIONAL, \
      "clock", "", "the remote recording's clock", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_ROSTER, "racer[].remote.roster", unknown_21e[10], remote.classes, 0x228, U8, 30, NONE, CONTROL, \
      PROVISIONAL, "classes[15],ships[15]", "", "the remote recording's classes and ships", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_MODES, "racer[].remote.modes", unknown_246, remote.modes, 0x246, U8, 32, NONE, CONTROL, \
      PROVISIONAL, "modes[0..31]", "", "the remote recording's modes", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_MODES_TAIL, "racer[].remote.modes_tail", unknown_246[0x20], remote.modes[0x20], 0x266, U8, 2, NONE, CONTROL, \
      PROVISIONAL, "modes[32],modes[33]", "", "the remote recording's last two modes", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_OFFSETS, "racer[].remote.offsets", unknown_268, remote.offsets, 0x268, S32, 32, NONE, CONTROL, PROVISIONAL, \
      "offsets[0..31]", "bits", "the remote recording's slot offsets", REC_NOTE) \
    RECORDING_MEMBER(F, RACER_REMOTE_EXTRA, "racer[].remote.extra", unknown_2e8, remote.extra, 0x2e8, U8, 4, NONE, CONTROL, PROVISIONAL, \
      "extra,unknown_e5_0..2", "", "the remote recording's extra flag and padding bytes", REC_NOTE) \
    F(RACER_UNKNOWN_2F0, "racer[].unknown_2f0", droid_section, 0x2f0, U32, 1, SECTION, RACE, ESTABLISHED, "section_index", \
      "index into the circuit sections", "the rescue droid's section", "droid_state.h; rescue_droid.c follows this Section pointer") \
    F(RACER_UNKNOWN_2F4, "racer[].unknown_2f4", unknown_2f4, 0x2f4, U16, 1, NONE, RACE, PROVISIONAL, \
      "unknown_2f4", "", "unnamed halfword", "not audited") \
    F(RACER_UNKNOWN_2F8, "racer[].unknown_2f8", droid_pos_x, 0x2f8, U32, 12, NONE, RACE, PROVISIONAL, \
      "unknown_2f8..unknown_324", "", "three groups of three words and a padding word", "not audited") \
    F(RACER_UNKNOWN_328, "racer[].unknown_328", droid_yaw, 0x328, U16, 7, NONE, RACE, PROVISIONAL, \
      "unknown_328..unknown_334", "", "unnamed halfwords", "not audited") \
    F(RACER_RACE_STATE, "racer[].race.state", state, 0x33c, U8, 1, NONE, RACE, ESTABLISHED, "state", "", \
      "the racer's state; 2 while rescued", "800f04e8's rescue install sets 2") \
    F(RACER_RACE_RESCUE, "racer[].race.rescue", droid_height, 0x33e, S16, 1, NONE, RACE, ESTABLISHED, \
      "unknown_33e", "", "the rescue word, 0x400 when installed", "800f04e8's rescue install sets 0x400") \
    F(RACER_UNKNOWN_344, "racer[].unknown_344", checkpoint_time_remaining, 0x344, S16, 4, NONE, RACE, PROVISIONAL, \
      "unknown_344,unknown_346_0..2", "", "unnamed halfwords", "not audited") \
    F(RACER_UNKNOWN_34C, "racer[].unknown_34c", f34c, 0x34c, U32, 1, NONE, RACE, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_RACE_BEST_LAPS, "racer[].race.best_laps", lap_best_marks, 0x350, U8, 8, NONE, RACE, ESTABLISHED, \
      "lap1..lap8", "flag", "which laps were the racer's best", \
      "80126e94 draws the best mark beside lap n's time when unknown_350[n] is set") \
    F(RACER_UNKNOWN_358, "racer[].unknown_358", lap_mark_flash_timer, 0x358, S32, 2, NONE, CAMERA, PROVISIONAL, \
      "unknown_358,unknown_35c", "", "unnamed words", "not audited") \
    F(RACER_CAMERA_SINK, "racer[].camera.sink", camera_sink, 0x360, S32, 1, NONE, CAMERA, ESTABLISHED, \
      "sink", "world units", "how far the camera sinks below its target: grows with the step length and " \
      "decays by 1/16", "the chase, player and reverse cameras (camera_chase.c, camera_player.c, " \
      "camera_reverse.c) add length >> 7, subtract sink >> 4 and lower the camera by it") \
    F(RACER_UNKNOWN_364, "racer[].unknown_364", replay_camera_timer, 0x364, S16, 1, NONE, CAMERA, PROVISIONAL, \
      "unknown_364", "", "unnamed halfword", "not audited") \
    F(RACER_UNKNOWN_370, "racer[].unknown_370", camera_left, 0x370, S16, 6, NONE, CAMERA, PROVISIONAL, \
      "unknown_370..unknown_37a", "", "unnamed halfwords; the original stores 0x370 as two bytes", \
      "RacerView in racer.h") \
    F(RACER_UNKNOWN_380, "racer[].unknown_380", lap_banner_timer, 0x380, S16, 1, NONE, CAMERA, PROVISIONAL, \
      "unknown_380", "", "unnamed halfword", "not audited") \
    F(RACER_RESCUE_TARGET, "racer[].rescue.target", target, 0x384, S32, 3, NONE, RACE, ESTABLISHED, "x,y,z", \
      "track world units", "where the rescue returns the ship: its section's position less 500 in y", \
      "only the track-return handler 800ef810 sets it (ship_control.h), on its timer-500 pass") \
    F(RACER_UNKNOWN_390, "racer[].unknown_390", target_pad_bytes, 0x390, U8, 4, NONE, RACE, PROVISIONAL, \
      "b0,b1,b2,b3", "", "unnamed bytes", "not audited") \
    F(RACER_RESCUE_SECTION, "racer[].rescue.section", target_section, 0x394, U32, 1, SECTION, RACE, \
      ESTABLISHED, "section_index", "index into the circuit's sections", "the section the rescue returns to", \
      "only 800ef810 sets it; it then steers toward the section's next") \
    F(RACER_UNKNOWN_398, "racer[].unknown_398", pickup_blink_timer, 0x398, S32, 1, NONE, CAMERA, PROVISIONAL, "w", "", \
      "unnamed word", "not audited") \
    F(RACER_CAMERA_HANDLER, "racer[].camera.handler", f39c, 0x39c, U32, 1, CODE, CAMERA, ESTABLISHED, \
      "function", "original function entry", "the racer's camera handler", \
      "801344f8 compares and installs reverse 800e9510, chase 800e8e14, alternate 800e913c, attached " \
      "800ea760; 8012268c calls it") \
    F(RACER_CAMERA_SAVED_HANDLER, "racer[].camera.saved_handler", unknown_3a0, 0x3a0, U32, 1, CODE, CAMERA, \
      ESTABLISHED, "function", "original function entry", "the camera handler a temporary view replaced", \
      "control_frame.c (801344f8) saves the current handler here and restores it")

/* The racer's camera, reached through racer +0x368 (ViewCamera, view.h);
 * its object (ViewCamera +0x00, ViewObject) and that object's rotation
 * (ViewObject +0x44, MATRIX). A null pointer is a legitimately absent
 * camera. */
#define SEM_CAMERA_FIELDS(F) \
    F(CAMERA_OBJECT_REF, "camera[].object.reference", object, 0x00, U32, 1, REFERENCE, CAMERA, ESTABLISHED, \
      "owner_row", "registered owner/row identity", "the camera transform object reference", \
      "racers_allocate.c allocates one object per camera; compared by registered owner identity") \
    F(CAMERA_SECTION, "camera[].section", section, 0x04, U32, 1, SECTION, CAMERA, ESTABLISHED, \
      "section_index", "index into the circuit's sections", "the section the camera is in", \
      "ViewCamera.section; the camera handlers track it for drawing") \
    F(CAMERA_ROTATION, "camera[].rotation", rot, 0x08, S16, 3, NONE, CAMERA, ESTABLISHED, "x,y,z", \
      "PS1 angle units", "the camera's angles", "ViewCamera.rot, set by the camera handlers") \
    F(CAMERA_LAG, "camera[].lag", lag, 0x14, S16, 3, NONE, CAMERA, PROVISIONAL, "x,y,z", "", \
      "the camera's lag", "ViewCamera.lag; readers not audited") \
    F(CAMERA_FLAG_1C, "camera[].flag_1c", flag_1c, 0x1c, U8, 1, NONE, CAMERA, PROVISIONAL, "flag_1c", "", \
      "the camera's flag byte", "ViewCamera.flag_1c; readers not audited")
#define SEM_CAMERA_OBJECT_FIELDS(F) \
    F(CAMERA_OBJECT_BASIS, "camera[].object.basis", local_m00, 0x00, S16, 9, NONE, CAMERA, PROVISIONAL, "matrix coefficients", "4096 = 1", "the object local basis", "TransformObject prefix, initialized by view_allocate.c") \
    F(CAMERA_OBJECT_PADDING, "camera[].object.padding", local_basis_pad, 0x12, U8, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform padding", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_OBJECT_CACHE, "camera[].object.cache", cached_transform, 0x20, U8, 32, NONE, CAMERA, PROVISIONAL, "components", "", "transform cache", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_OBJECT_PAD_42, "camera[].object.pad_42", dirty_pad, 0x42, U8, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform pad_42", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_OBJECT_PARENT, "camera[].object.parent", parent, 0x44, U32, 1, REFERENCE, CAMERA, PROVISIONAL, "components", "", "transform parent", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_OBJECT_TAIL, "camera[].object.tail", unknown_48, 0x48, S32, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform tail", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_POSITION, "camera[].position", local_tx, 0x14, S32, 3, NONE, CAMERA, ESTABLISHED, "x,y,z", \
      "track world units", "where the camera is", "ViewObject x/y/z of the camera's object, which the camera " \
      "handlers place (camera_chase.c, camera_player.c)") \
    F(CAMERA_OBJECT_UNKNOWN_40, "camera[].object.unknown_40", transform_dirty, 0x40, S16, 1, NONE, CAMERA, \
      PROVISIONAL, "h", "", "the camera object's halfword", "not audited")
#define SEM_CAMERA_MATRIX_FIELDS(F) \
    F(CAMERA_TRANSFORM_PADDING, "camera[].transform.padding", local_basis_pad, 0x12, U8, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform padding", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_TRANSFORM_CACHE, "camera[].transform.cache", cached_transform, 0x20, U8, 32, NONE, CAMERA, PROVISIONAL, "components", "", "transform cache", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_TRANSFORM_PAD_42, "camera[].transform.pad_42", dirty_pad, 0x42, U8, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform pad_42", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_TRANSFORM_PARENT, "camera[].transform.parent", parent, 0x44, U32, 1, REFERENCE, CAMERA, PROVISIONAL, "components", "", "transform parent", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_TRANSFORM_TAIL, "camera[].transform.tail", unknown_48, 0x48, S32, 2, NONE, CAMERA, PROVISIONAL, "components", "", "transform tail", "transform_object.h; view_allocate.c allocates a full 0x50-byte transform") \
    F(CAMERA_TRANSFORM_FLAGS, "camera[].transform.flags", transform_dirty, 0x40, S16, 1, NONE, CAMERA, PROVISIONAL, "flags", "", "transform state halfword", "transform_object.h") \
    F(CAMERA_MATRIX, "camera[].matrix", local_m00, 0x00, S16, 9, NONE, CAMERA, ESTABLISHED, \
      "m00,m01,m02,m10,m11,m12,m20,m21,m22", "4096 = 1", "the camera's rotation matrix", \
      "the MATRIX the camera's object points at (ViewObject.rotation), built from its angles for the view") \
    F(CAMERA_TRANSLATION, "camera[].translation", local_tx, 0x14, S32, 3, NONE, CAMERA, PROVISIONAL, "x,y,z", "", \
      "the rotation matrix's translation", "MATRIX.t; readers not audited")

/* The weapon pool: thirty 0x60-byte Weapon records (weapon.h) at *801d4b08.
 * The rows tile the record; check-semantic proves it. */
#define SEM_WEAPON_FIELDS(F) \
    F(WEAPON_LIFE, "weapon[].life", life, 0x00, S16, 1, NONE, WEAPONS, ESTABLISHED, "life", \
      "updates; above 0 live, -1 ending, 0 free", "the record's remaining life", \
      "8015b88c clears it with the type; missile_update.c counts it down; track_wave.c and " \
      "gate_hazard_update.c end live type 4/6/8 records on their section with -1") \
    F(WEAPON_HEIGHT, "weapon[].height", height, 0x02, S16, 1, NONE, WEAPONS, PROVISIONAL, "height", "", \
      "the record's height", "weapon.h name") \
    F(WEAPON_FLAGS, "weapon[].flags", flags, 0x04, U8, 2, NONE, WEAPONS, PROVISIONAL, "flags,unknown_05", "", \
      "the record's flags", "weapon.h name") \
    F(WEAPON_SLOT, "weapon[].slot", slot, 0x06, S16, 1, NONE, WEAPONS, ESTABLISHED, "slot", \
      "index into the weapon slots *801d7344", "the scene slot the record draws through", \
      "missile_update.c frees DAT_801d7344[slot] when the record ends") \
    F(WEAPON_SECTION, "weapon[].section", section, 0x08, U32, 1, SECTION, WEAPONS, ESTABLISHED, \
      "section_index", "index into the circuit's sections", "the section the record is in; a free record (life 0) has none", \
      "missile_update.c reads the section's faces; track_wave.c matches records by section; weapons_reset.c clears " \
      "only life and type, so a free record keeps the previous circuit's pointer until launch rewrites it") \
    F(WEAPON_DIRECTION, "weapon[].direction", dir, 0x0c, S32, 3, NONE, WEAPONS, PROVISIONAL, "x,y,z", "", \
      "the record's direction", "weapon.h name") \
    F(WEAPON_UNKNOWN_18, "weapon[].unknown_18", dir_pad, 0x18, U8, 4, NONE, WEAPONS, PROVISIONAL, \
      "b0,b1,b2,b3", "", "unnamed bytes", "not audited") \
    F(WEAPON_VELOCITY, "weapon[].velocity", vel, 0x1c, S32, 3, NONE, WEAPONS, PROVISIONAL, "x,y,z", "", \
      "the record's velocity", "weapon.h name") \
    F(WEAPON_UNKNOWN_28, "weapon[].unknown_28", velocity_pad, 0x28, U8, 4, NONE, WEAPONS, PROVISIONAL, \
      "b0,b1,b2,b3", "", "unnamed bytes", "not audited") \
    F(WEAPON_POSITION, "weapon[].position", pos, 0x2c, S32, 4, NONE, WEAPONS, ESTABLISHED, "x,y,z,pad", \
      "track world units", "where the record is", \
      "missile_update.c places explosions (80136d0c) and contacts at pos") \
    F(WEAPON_LAUNCH_HEADING, "weapon[].launch_heading", unknown_3c, 0x3c, S32, 3, NONE, WEAPONS, ESTABLISHED, \
      "x,y,z", "direction >> 6", "launch owner's heading for type-zero owners, zero otherwise", \
      "retail missile aim (80158388) stores XYZ at +0x3c, +0x40 and +0x44") \
    F(WEAPON_UNKNOWN_48, "weapon[].unknown_48", unknown_3c[12], 0x48, U32, 1, NONE, WEAPONS, PROVISIONAL, \
      "word", "", "retail-only word after launch heading", \
      "no access in audited retail missile and live pickup/draw paths; guarded in ag3-oracle") \
    F(WEAPON_ANGLES, "weapon[].angles", angle_x, 0x4c, S16, 2, NONE, WEAPONS, PROVISIONAL, "x,y", \
      "PS1 angle units", "the record's angles", "weapon.h names") \
    F(WEAPON_UNKNOWN_50, "weapon[].unknown_50", angle_z_bytes, 0x50, U8, 2, NONE, WEAPONS, PROVISIONAL, "b0,b1", \
      "", "unnamed bytes", "not audited") \
    F(WEAPON_TARGET, "weapon[].target", target, 0x52, S8, 1, NONE, WEAPONS, PROVISIONAL, "target", \
      "ship slot, -1 none", "the record's target", "weapon.h name") \
    F(WEAPON_OWNER, "weapon[].owner", owner, 0x53, U8, 1, NONE, WEAPONS, ESTABLISHED, "owner", "ship slot", \
      "the ship that fired the record", "missile_update.c reports the owner with the type (80104750)") \
    F(WEAPON_TYPE, "weapon[].type", type, 0x54, U8, 1, NONE, WEAPONS, ESTABLISHED, "type", "weapon type", \
      "what the record is", "8015b88c clears it; track_wave.c and gate_hazard_update.c select types 4, 6, " \
      "8 and 10") \
    F(WEAPON_UNKNOWN_55, "weapon[].unknown_55", retail_hook_bytes, 0x55, U8, 3, NONE, WEAPONS, PROVISIONAL, \
      "bytes 0x55..0x57", "", "retail-only bytes between kind and the callback pointers", \
      "no access in audited original weapon update, draw and reset paths; guarded in ag3-oracle") \
    F(WEAPON_CALLBACK, "weapon[].callback", retail_hook_bytes[3], 0x58, U32, 1, CODE, WEAPONS, ESTABLISHED, \
      "function", "callback role", "the weapon simulation hook", "callback.h; weapon_callbacks.c calls positive records") \
    F(WEAPON_NOTIFY, "weapon[].notify", retail_hook_bytes[7], 0x5c, U32, 1, CODE, WEAPONS, ESTABLISHED, \
      "function", "callback role", "the weapon drawing hook", "callback.h; weapon_notifies.c calls positive records with a notify")

/* The sound driver's 24 voice channels (SpuChannel, 0x24 bytes at 801d63ec)
 * and 24 effect slots (SfxSlot, 0x20 bytes at 801d674c), sfx_voices.h.
 * Their rows tile both records. */
#define SND_NOTE "sfx_voices.h/sound_state.h name it; M owns them as ShipSoundChannel/ShipSoundSlot " \
                 "(semantic_native.c)"
#define SEM_SOUND_VOICE_FIELDS(F) \
    F(VOICE_DIRTY, "sound.voice[].dirty", dirty, 0x00, U32, 1, NONE, SOUND, PROVISIONAL, "dirty", "", \
      "the voice's pending register update", SND_NOTE) \
    F(VOICE_SAMPLE, "sound.voice[].sample", unknown_04, 0x04, U32, 1, NONE, SOUND, PROVISIONAL, "spu_addr", \
      "SPU RAM byte address", "the sample the voice plays", SND_NOTE) \
    F(VOICE_STATE, "sound.voice[].state", voice_flags, 0x08, U32, 2, NONE, SOUND, PROVISIONAL, \
      "flags,unknown_0c", "bit 0 in use", "whether the voice is in use", \
      "the native boundary rejects an in-use voice (bit 0) whose owner is not a slot 0..23") \
    F(VOICE_VOLUME, "sound.voice[].volume", vol_left, 0x10, S32, 2, NONE, SOUND, PROVISIONAL, "left,right", \
      "SPU volume", "the voice's volume per side", SND_NOTE) \
    F(VOICE_PITCH, "sound.voice[].pitch", pitch, 0x18, S32, 1, NONE, SOUND, PROVISIONAL, "pitch", \
      "SPU pitch, 4096 = sample rate", "the voice's pitch", SND_NOTE) \
    F(VOICE_OWNER, "sound.voice[].owner", owner, 0x1c, S32, 1, NONE, SOUND, ESTABLISHED, "slot", \
      "effect slot 0..23", "the effect slot playing on the voice", \
      "the native boundary requires it in 0..23 for an in-use voice")
#define SEM_SOUND_SLOT_FIELDS(F) \
    F(SLOT_HEADER, "sound.slot[].header", lifetime, 0x00, U32, 2, NONE, SOUND, PROVISIONAL, \
      "unknown_00,unknown_04", "", "the slot's first words", "not audited") \
    F(SLOT_IN_USE, "sound.slot[].in_use", flags, 0x08, U32, 1, NONE, SOUND, ESTABLISHED, "flags", \
      "bit 0 in use", "whether the effect slot is playing", \
      "801225f8 returns the first slot whose bit 0 is clear") \
    F(SLOT_MODE, "sound.slot[].mode", mode, 0x0c, U32, 1, NONE, SOUND, PROVISIONAL, "mode", "bit set", \
      "the effect's mode; bit 3 tested by the native boundary", SND_NOTE) \
    F(SLOT_UNKNOWN_10, "sound.slot[].unknown_10", pitch_scale, 0x10, U32, 2, NONE, SOUND, PROVISIONAL, \
      "unknown_10,unknown_14", "", "unnamed words", "not audited") \
    F(SLOT_VOICES, "sound.slot[].voices", channel0, 0x18, S8, 2, NONE, SOUND, PROVISIONAL, "voice0,voice1", \
      "voice channel, -1 none", "the voices the effect plays on", SND_NOTE) \
    F(SLOT_MIX, "sound.slot[].mix", volume, 0x1a, U8, 3, NONE, SOUND, PROVISIONAL, "volume,pan,pan_second", \
      "", "the effect's volume and panning (spatialization)", SND_NOTE)

/* Globals: member is unused (`_`); offset is the original address. */
#define SEM_GLOBAL_FIELDS(F) \
    F(RACE_CLOCK, "race.clock", _, 0x80173ae8, S32, 1, NONE, RACE, PROVISIONAL, "clock", \
      "2 per PAL field in race1", "the race clock: counts through the pre-race, then race time", \
      "control word of 80157398/route markers/weapon dispatch (bit 2) and start control's launch; " \
      "observed -1 at the first update, 0..600 pre-race, restarting at 40") \
    F(RACE_TICK, "race.tick", _, 0x80173aec, S32, 1, NONE, RACE, ESTABLISHED, "tick", "updates", \
      "the update counter", "control frame, camera and HUD clock; random query input random_b") \
    F(RACE_SPEED_SCALE, "race.speed_scale", _, 0x80173af8, S32, 1, NONE, RACE, ESTABLISHED, "fields", \
      "PAL fields per update, clamped 2..6", "how far each update advances physics", \
      "8012268c sets it from the fields since the last update; 800f04e8 and the surface contact scale by it") \
    F(RACE_PHYSICS_SHIFT, "race.physics_shift", _, 0x80173afc, S32, 1, NONE, PHYSICS, ESTABLISHED, "shift", \
      "bit shift", "the physics integration shift", "800f04e8/800ec654 shift by it") \
    F(RACE_COUNTDOWN_FLAGS, "race.countdown.flags", _, 0x801d1b3c, U8, 8, NONE, RACE, PROVISIONAL, \
      "unknown_00,started,halt,no_pad,pause_owner,run_on,halt_changed,unknown_07", \
      "", "the countdown owner's bytes: started, halt reason, no-pad, pause owner, run-on frames, halt notice", \
      "start control names 801d1b3d started; 801344f8 runs the countdown while halt is zero or run_on " \
      "nonzero; 8012268c's exit loop decrements run_on; 80115848 sends halt_changed to the link peer") \
    F(RACE_COUNTDOWN, "race.countdown.value", _, 0x801d1b44, S16, 1, NONE, RACE, PROVISIONAL, "countdown", "", \
      "the countdown halfword", "CountdownState.countdown") \
    F(RACE_COUNTDOWN_TAIL, "race.countdown.tail", _, 0x801d1b46, U8, 3, NONE, RACE, PROVISIONAL, \
      "exit_timer,unknown_0b,link_setup_state", "", "the countdown owner's last bytes", \
      "80113eb4 sends the link setup state in packet byte 7; retail frontend also writes it at 801d1b48") \
    F(RACE_START_COUNTDOWN, "race.start_countdown", _, 0x80175cd4, S32, 1, NONE, RACE, ESTABLISHED, \
      "countdown", "updates", "the start control's countdown to launch", "801196cc (start_control.h)") \
    F(RACE_MODE, "race.mode", _, 0x801973cc, S32, 1, NONE, RACE, ESTABLISHED, "mode", "1 records, 2 replays", \
      "whether the race records or replays", "801344f8 (control_frame.h); 8012268c tests 2") \
    F(RACE_PHASE, "race.phase", _, 0x80194b90, S32, 1, NONE, RACE, ESTABLISHED, "phase", "", \
      "the game phase; 99 at the menu", "801344f8 plays the remote recording in phase 1") \
    F(RACE_VIEWED, "race.viewed", _, 0x8019be44, S32, 1, NONE, RACE, ESTABLISHED, "racer", "racer index", \
      "the racer the player views and drives", "801344f8 decodes the viewed racer's pad as player 0") \
    F(RACE_RESTART, "race.restart", _, 0x8018f0a4, S32, 1, NONE, RACE, ESTABLISHED, "restart", "flag", \
      "set to leave the update loop for a restart", "8012268c 801247b8/801247c0 return to 80123060") \
    F(RACE_RACERS, "race.racers", _, 0x80198628, U16, 1, NONE, RACE, ESTABLISHED, "count", "racers", \
      "how many racer rows are live", "801339a4 narrows count to u16") \
    F(RACE_STRONG_PADS, "race.strong_pads", _, 0x8018ae41, U8, 1, NONE, PHYSICS, ESTABLISHED, "strong", "flag", \
      "speed pads push harder", "800f04e8 pad strength 0x268 against 0x4d") \
    F(RACE_RANDOM_A, "race.random_a", _, 0x80173a8c, S32, 1, NONE, RACE, PROVISIONAL, "random_a", "", \
      "the first random query input", "80104a1c/48/74 query inputs (ship_geometry.h)") \
    F(CONTROL_EDGE_PENDING, "control.edge_pending", _, 0x80175ce4, U8, 1, NONE, CONTROL, ESTABLISHED, \
      "pending", "", "an input edge waiting to be taken", "8011bd4c via 801344f8") \
    F(CONTROL_EDGE_LATCHED, "control.edge_latched", _, 0x80175ce5, S8, 1, NONE, CONTROL, ESTABLISHED, \
      "latched", "", "the latched input edge", "8011bd4c via 801344f8") \
    F(EFFECT_RANDOM, "rng.effects_state", _, 0x80173a94, U32, 1, NONE, RACE, ESTABLISHED, "state", "shift/xor state", "shared effect and weapon random state", "80104aa0/rng.h and effect_particle_spawn.c update this state") \
    F(WRECK_COUNTERS, "race.wrecks", _, 0x801e9da4, S32, 15, NONE, RACE, ESTABLISHED, "ship slots 0..14", "wrecks", "per-ship wreck counters", "control_frame.c reads the array; 80134964 advances wreck/restart decisions") \
    F(PICKUP_RESERVATION, "weapon.four_reserved", _, 0x80178364, U8, 1, NONE, WEAPONS, ESTABLISHED, "reserved", "flag", "type-four pickup reservation", "weapons_reset.c clears pickup_four_reservation; pickup controls reserve it") \
    F(PICKUP_TARGETS, "weapon.targeted", _, 0x801ea988, U8, 15, NONE, WEAPONS, ESTABLISHED, "ship slots 0..14", "flags", "per-ship target reservations", "weapons_reset.c clears all fifteen; drain launch/cancel updates them") \
    F(PICKUP_FIVE_TIMERS, "weapon.five_timers", _, 0x801e9d68, S32, 15, NONE, WEAPONS, ESTABLISHED, "ship slots 0..14", "updates", "pickup-five lifetime per ship", "semantic_native.c: ShipWeapons.timers5") \
    F(PICKUP_ELEVEN_TIMERS, "weapon.eleven_timers", _, 0x801e9e04, S32, 15, NONE, WEAPONS, ESTABLISHED, "ship slots 0..14", "updates", "pickup-eleven lifetime per ship", "semantic_native.c: ShipWeapons.timers11") \
    F(PARTICLE_FREE_COUNT, "effect.particle.free_count", _, 0x801762bc, U32, 1, NONE, ANIMATION, ESTABLISHED, "count", "slots", "number of free particle indices", "effect_particle_spawn.c consumes the last index; rebuild repopulates the stack") \
    F(PARTICLE_FREE_STACK, "effect.particle.free_indices", _, 0x801e2178, U32, 31, NONE, ANIMATION, ESTABLISHED, "pool slot indices in allocation order", "slots", "particle free stack including retained unused entries", "particle_pool.h; effect_particle_rebuild.c and effect_particle_spawn.c") \
    F(DEBRIS_RING, "effect.debris.ring", _, 0x801e1b10, S32, 3, NONE, ANIMATION, PROVISIONAL, "mask,index,unknown_08", "", "debris ring cursor and mask", "effect_debris_init.c and effect_debris_spawn.c") \
    F(TRAIL_RING, "effect.trail.ring", _, 0x801e1f08, S32, 2, NONE, ANIMATION, PROVISIONAL, "mask,index", "", "trail ring cursor and mask", "effect_debris_init.c and effect_debris_update.c") \
    F(TRAIL_ENABLED, "effect.trail.enabled", _, 0x80176280, U8, 1, NONE, ANIMATION, ESTABLISHED, "enabled", "flag", "whether the debris trail bank is allocated", "effect_debris_init.c guards allocation and effect_debris_update.c guards updates") \
    F(BACKDROP_COUNTS, "effect.backdrop.counts", _, 0x801e21f4, S32, 7, NONE, ANIMATION, PROVISIONAL, "sprites,tiles,unknown_08,objects,polys,groups,unknown_18", "", "backdrop pool configuration", "backdrop.h and backdrop_init.c") \
    F(BACKDROP_FLAGS, "effect.backdrop.flags", _, 0x801e2470, U8, 4, NONE, ANIMATION, ESTABLISHED, "group0,group1,group2,group3", "flags", "per-group visibility/update flags", "backdrop_update.c bounds tests decide whether a group advances") \
    F(SOUND_ENABLED, "sound.driver.enabled", _, 0x80175e68, U8, 1, NONE, SOUND, ESTABLISHED, "enabled", "flag byte", "driver playback enable", "sfx_voices.h SFX_GATE_SETTING; sound_reverb.h ShipSoundReverb.enabled; sound_state.c guards playback") \
    F(SOUND_REVERB_RESERVED, "sound.driver.reverb_reserved", _, 0x80175e69, U8, 1, NONE, SOUND, ESTABLISHED, "reserved", "flag byte", "reverb memory reservation state", "sound_reverb.c reserves reverb memory; semantic_native.c maps ShipSoundReverb.reserved") \
    F(SOUND_REVERB_ACTIVE, "sound.driver.reverb_active", _, 0x80175e6a, U8, 1, NONE, SOUND, ESTABLISHED, "active", "flag byte", "reverb activation state", "sound_reverb.c guards activation with reserved and active; semantic_native.c maps ShipSoundReverb.active") \
    F(SOUND_VOICE_CALLBACKS, "sound.driver.voice_callbacks", _, 0x80175e6b, U8, 1, NONE, SOUND, ESTABLISHED, "enabled", "flag byte", "protected voice completion callback gate", "sound_state.c ship_sound_update; semantic_native.c maps voice_callbacks_enabled from DAT_80175e6b") \
    F(SOUND_RETAINED_6C, "sound.driver.retained_6c", _, 0x80175e6c, U8, 1, NONE, SOUND, PROVISIONAL, "unknown_6c", "", "unnamed driver byte that no retail instruction addresses", "retail symbol sfx_unknown_6c; a full-executable scan (ag3-oracle:tools/psx_address_refs.py) finds no displacement, materialised base or computed pointer, so there is no reader or writer to own; excluded from E-M") \
    F(SOUND_READY, "sound.driver.ready", _, 0x80175e6d, U8, 1, NONE, SOUND, ESTABLISHED, "ready", "flag byte", "playback ready gate", "sfx_voices.h SFX_GATE_READY; sound_state.c ship_sound_ready and playback guards") \
    F(SOUND_RETAINED_6E, "sound.driver.retained_6e", _, 0x80175e6e, U8, 2, NONE, SOUND, PROVISIONAL, "unknown_6e,unknown_6f", "", "unnamed driver byte that no retail instruction addresses", "retail symbols sfx_unknown_6e/sfx_unknown_6f; a full-executable scan (ag3-oracle:tools/psx_address_refs.py) finds no displacement, materialised base or computed pointer, so there is no reader or writer to own; excluded from E-M") \
    F(SOUND_CD_VOLUME, "sound.driver.cd_volume", _, 0x80175e70, U8, 1, NONE, SOUND, ESTABLISHED, "level", "0..255", "game-owned CD gain before the SDK scale", "801220ac stores level at DAT_80175e70; sound_init.c and semantic_native.c map cd_volume") \
    F(SOUND_MASTER_VOLUME, "sound.driver.master_volume", _, 0x80175e71, U8, 2, NONE, SOUND, ESTABLISHED, "left,right", "0..255", "per-channel game gain applied to effect slots", "sfx_voices.h SFX_MASTER_VOL0/1; 801220ac stores both; sound_state.c reads master_volume[2]") \
    F(SOUND_RETAINED_73, "sound.driver.retained_73", _, 0x80175e73, U8, 1, NONE, SOUND, PROVISIONAL, "unknown_73", "", "unnamed driver byte that no retail instruction addresses", "retail symbol sfx_unknown_73; a full-executable scan (ag3-oracle:tools/psx_address_refs.py) finds no displacement, materialised base or computed pointer, so there is no reader or writer to own; excluded from E-M") \
    F(SOUND_UPLOADED_BYTES, "sound.driver.uploaded_bytes", _, 0x80175e74, U32, 1, NONE, SOUND, ESTABLISHED, "bytes", "bytes", "cumulative upload counter", "semantic_native.c maps ShipSoundState.uploaded_bytes") \
    F(SOUND_VOICE_CURSOR, "sound.driver.voice_cursor", _, 0x80175e78, U8, 1, NONE, SOUND, ESTABLISHED, "voice_cursor", "channel index", "round-robin automatic voice allocation cursor", "sound_state.c ship_sound_channel_allocate; semantic_native.c maps voice_cursor from DAT_80175e78") \
    F(SOUND_CURSOR_RETAINED, "sound.driver.cursor_retained", _, 0x80175e79, U8, 3, NONE, SOUND, PROVISIONAL, "unknown_79,unknown_7a,unknown_7b", "", "unnamed driver byte that no retail instruction addresses", "retail symbols sfx_unknown_79/7a/7b; a full-executable scan (ag3-oracle:tools/psx_address_refs.py) finds no displacement, materialised base or computed pointer, so there is no reader or writer to own; excluded from E-M") \
    F(SOUND_RELEASE_MASK, "sound.driver.release_mask", _, 0x80175e9c, U32, 1, NONE, SOUND, ESTABLISHED, "mask", "voice bitmask", "pending voice releases", "semantic_native.c maps ShipSoundState.release_mask") \
    F(SOUND_MUTE_TICKS, "sound.driver.mute_ticks", _, 0x80175ea0, S32, 1, NONE, SOUND, ESTABLISHED, "ticks", "updates", "sound mute countdown", "semantic_native.c maps ShipSoundState.mute_ticks") \
    F(BIRD_COUNT, "world.bird.count", _, 0x80187ce8, S32, 1, NONE, ANIMATION, ESTABLISHED, "count", "", "live ambient bird count", "bird_init.c and bird_project.c") \
    F(BIRD_UNUSED_COUNT, "world.bird.unused_category", _, 0x80188114, S32, 1, NONE, ANIMATION, ESTABLISHED, "count", "", "original always-zero category omitted by native64", "bird_init.c: DAT_80188114 is zeroed before its only reads in allocation guard/size; no other nonzero writer; ShipBirds omits it") \
    F(BIRD_GULL_COUNT, "world.bird.gulls", _, 0x80188118, S32, 1, NONE, ANIMATION, ESTABLISHED, "count", "", "gull model count", "bird_init.c track table; bird_layout.c gull models and setups; ShipBirds.gull_count") \
    F(BIRD_BBIRD_COUNT, "world.bird.bbirds", _, 0x801883a4, S32, 1, NONE, ANIMATION, ESTABLISHED, "count", "", "bbird model count", "bird_init.c track table; bird_layout.c bbird models and setups; ShipBirds.bbird_count") \
    F(ENGINE_PULSE, "sound.engine.pulse", _, 0x8017622c, S16, 2, NONE, SOUND, ESTABLISHED, "listener0,listener1", "", "engine pulse levels", "fun_801373f4.c decrements each pulse by ten") \
    F(ENGINE_ACTIVE, "sound.engine.active", _, 0x80176230, U8, 1, NONE, SOUND, ESTABLISHED, "active", "", "engine start guard", "fun_801364ac.c") \
    F(ENGINE_REVERB, "sound.engine.reverb_level", _, 0x80176234, S32, 1, NONE, SOUND, ESTABLISHED, "level", "", "engine reverb level", "fun_801373f4.c ramps to 0..100") \
    F(ENGINE_REVERB_GATE, "sound.engine.reverb_gate", _, 0x80176270, U8, 1, NONE, SOUND, ESTABLISHED, "gate", "", "engine reverb gate", "fun_801373f4.c") \
    F(SOUND_OUTPUT, "sound.driver.output", _, 0x801d6e54, U8, 2, NONE, SOUND, ESTABLISHED, "reverb_depth,output_mode", "", "reverb depth and output mode", "sound_reverb.h; semantic_native.c") \
    F(SOUND_REVERB_BLOCKED, "sound.engine.reverb_blocked", _, 0x8018ae94, S32, 1, NONE, SOUND, ESTABLISHED, "blocked", "", "link mode blocks engine reverb", "fun_801373f4.c") \
    F(RACE_SECOND_VIEWED, "race.second_viewed", _, 0x8018ae98, S32, 1, NONE, RACE, ESTABLISHED, "racer", "", "second listener racer selection", "fun_80136f58.c") \
    F(RACE_POLL_TIME, "race.poll_time", _, 0x80173ae0, S32, 1, NONE, RACE, ESTABLISHED, "time", "", "absolute controller poll clock divided by ten; includes pre-race history", "8011ff98 adds 20 per callback; 8012bb58 and race_timing.c sample FUN_801208b8()/10; race_result.c, 80129458 and 8012995c use (clock & 63) >= 33 for cursor blinking") \
    F(RACE_PREVIOUS_TIME, "race.previous_time", _, 0x80173ae4, S32, 1, NONE, RACE, ESTABLISHED, "time", "", "previous absolute poll-clock stamp; only zero/nonzero is consumed", "8012bb58 initializes from FUN_801208b8()/10; race_timing.c tests zero to clear update_delta/auxiliary_clock, then copies poll_time at return; no elapsed subtraction uses it") \
    F(RACE_UPDATE_DELTA, "race.update_delta", _, 0x801ce214, S32, 1, NONE, RACE, ESTABLISHED, "delta", "", "race clock update delta", "race_timing.c speed_scale * 2") \
    F(RACE_AUX_CLOCK, "race.auxiliary_clock", _, 0x801cda30, S32, 1, NONE, RACE, ESTABLISHED, "clock", "", "auxiliary race clock", "race_timing.h and race_timing.c") \
    F(RACE_PULSE_CLOCK, "race.pulse_clock", _, 0x80174830, S32, 1, NONE, RACE, ESTABLISHED, "clock", "", "absolute energy-easing stamp; retained across race restarts", "initial data 80174830 is zero; race_timing.c uses signed wraparound (poll_time - pulse_clock) >= 21, copies poll_time and moves viewed energy display by two; 8012bb58 does not reset this stamp") \
    F(HUD_ENERGY_TARGET, "hud.energy.target", _, 0x801ea75c, S32, 15, NONE, HUD, ESTABLISHED, "ship slots 0..14", "", "per-ship target energies", "race_timing.c and hud_draw.c") \
    F(HUD_ENERGY_DISPLAY, "hud.energy.display", _, 0x801ea998, S32, 15, NONE, HUD, ESTABLISHED, "ship slots 0..14", "", "per-ship displayed energies", "race_timing.c eases viewed energy by two units") \
    F(HUD_ENERGY_FRACTION, "hud.energy.fraction", _, 0x801ea798, S32, 15, NONE, HUD, ESTABLISHED, "ship slots 0..14", "", "per-ship energy fraction", "hud_draw.c uses fractions for energy number") \
    F(HUD_TIMERS, "hud.timers", _, 0x801ce908, S32, 15, NONE, HUD, ESTABLISHED, "ship slots 0..14", "", "HUD countdowns per ship", "race_timing.c decrements positive entries") \
    F(RACE_TALLIES, "race.tallies", _, 0x8018ad64, U8, 31, NONE, RACE, ESTABLISHED, "two fifteen-ship lanes and total", "", "checkpoint lap tallies", "race_timing.c increments per-ship and total lanes; hud_standing.c displays them") \
    F(RACE_SCORES, "race.scores", _, 0x8017c484, U32, 15, NONE, RACE, ESTABLISHED, "ship slots 0..14", "", "per-ship scores", "hud_widgets.h ShipHudStanding.scores; 8017c484 is BSS and 8012bb58's 8010271c clears all fifteen before the first start, so entry contents are front-end scratch") \
    F(RACE_TARGET, "race.target", _, 0x80194b28, S32, 1, NONE, RACE, ESTABLISHED, "target", "", "race ranking/checkpoint target", "hud_widgets.h ShipHudStanding.target") \
    F(HUD_PAUSE, "hud.pause", _, 0x80175f70, S32, 1, NONE, HUD, ESTABLISHED, "pause", "", "pause selection, -1 while no pause menu", "hud_widgets.h ShipHudFrame.pause") \
    F(HUD_SHADE, "hud.shade", _, 0x8017330c, S32, 1, NONE, HUD, ESTABLISHED, "shade", "", "HUD shade state", "hud_energy.c and HUD widget owner") \
    F(HUD_DISABLED, "hud.disabled", _, 0x80173f98, S32, 1, NONE, HUD, ESTABLISHED, "disabled", "", "HUD drawing disable state", "hud_draw.c and HUD widget owner") \
    F(RACE_POSITIONS_PER_LAP, "race.positions_per_lap", _, 0x801cd9a0, S16, 1, NONE, RACE, ESTABLISHED, "count", "", "wrapped track positions per lap", "lap_slot.h, AI and HUD rival comparisons") \
    F(RACE_ROUTE_COUNT, "race.route_count", _, 0x801973c0, S32, 1, NONE, RACE, ESTABLISHED, "count", "lap routes", "numbered routes in the current lap table", "fun_8011290c.c assigns contiguous Section.route indices and DAT_801973c0; circuit_number_routes.c owns ShipCircuitResources.route_count; circuit_laps.c constructs this many live entries") \
    F(RACE_ACTIVE_ORDER_COUNT, "race.order_count", _, 0x801973d0, S16, 1, NONE, RACE, ESTABLISHED, "count", "", "active ship order count", "hud_widgets.h rival order count")

#endif
