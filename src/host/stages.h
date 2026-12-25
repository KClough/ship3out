#ifndef SHIP_HOST_STAGES_H
#define SHIP_HOST_STAGES_H

#include "turn.h"

int host_configure(Host *host, int argc, char **argv);
int host_plan_session(Host *host);
int host_prepare_storage(Host *host);
int host_start_workers(Host *host);
int host_open_window(Host *host);
int host_start_playback(Host *host);
int host_start_runtime(Host *host);
int host_finish(Host *host);
bool host_poll_events(Host *host, HostTurn *turn);
void host_hotkeys(Host *host, HostTurn *turn);
bool host_menu(Host *host, HostTurn *turn);
void host_feedback(Host *host, HostTurn *turn);
void host_prepare_settings(const Host *host, HostTurn *turn);
void host_sample_input(Host *host, HostTurn *turn);
bool host_playback_controls(Host *host, HostTurn *turn);
TurnResult host_finish_playback(Host *host, HostTurn *turn);
bool host_restore_playback(HostPlayback *player, Machine *ref, const PlaybackTurn *replay, bool report);
TurnResult host_select_view(Host *host, HostTurn *turn);
void host_schedule(Host *host, HostTurn *turn);
bool host_present_due(Host *host, HostTurn *turn);
void host_pace(Host *host, HostTurn *turn);
void host_route_inputs(Host *host, HostTurn *turn);
bool host_send(Host *host, HostTurn *turn, int pass);
void host_receive(Host *host, HostTurn *turn, int pass);
bool host_sync(Host *host, HostTurn *turn);
bool host_compare(Host *host, HostTurn *turn);
void host_check_replay(Host *host, const HostTurn *turn);
bool host_record(HostPlayback *player, Machine *ref, FieldInput *field, const Config *cfg, unsigned pad_count,
                 uint32_t loads);
bool host_draw(Host *host, HostTurn *turn);

#endif
