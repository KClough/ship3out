/* Retail 80104ac4, 8011767c, 80117790, 8012482c, 801577b0, 8015b7e4.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "startup_assets.h"
#include "transform_ops.h"
#include "progression.h"
#include "effects.h"
#include "ship_abort.h"
#include <string.h>

void ship_startup_fonts_load(ShipStartupFonts *state)
{
    ship_font_resources_load(state->fonts, state->textures, state->batch, state->bank,
                             state->packets, state->head);
    if (state->publish) state->publish(state);
    ship_resources_begin(state->runtime, state->display, state->loading_callback);
    ship_hud_load(state->textures, state->batch, state->hud_banks, state->hud);
}

s32 ship_frontend_return(s32 kind, s32 state, s16 selection, s16 mode)
{
    if (kind == 2)
        return state == 7 || ((state == 21 || state == 14 || state == 15) && selection == 1) ||
               (state == 36 && mode == 5);
    if (kind == 1)
        return state != 7 && !((state == 21 || state == 14 || state == 15) && selection == 1);
    return 0;
}

void ship_roster_defaults(RosterEntry *entry, CodeState *codes,
                          ShipControllerPoll *poll, ShipBiosRandom *random,
                          const char *first_name, const char *second_name)
{
    if (entry->startup_tag != 0x25345327) {
        entry->startup_tag = 0x25345327;
        entry->music_selection = 1;
        entry->unknown_0e = 150;
        entry->music_volume = entry->sfx_volume = entry->unknown_22 = entry->unknown_24 = 75;
        entry->mono_audio = 1;
        entry->speed_class = 0;
    }
    entry->p2_rumble_enabled = entry->p1_rumble_enabled = entry->camera_preset = 1;
    entry->p1_twist_endpoint = entry->p2_twist_endpoint = 80;
    entry->p1_twist_center_offset = entry->p2_twist_center_offset = 0;
    entry->p1_twist_dead_zone = entry->p2_twist_dead_zone = 6;
    ship_controller_calibrate(poll, 0, 0, 6, 80, 0, 255);
    ship_controller_calibrate(poll, 4, entry->p2_twist_center_offset, entry->p2_twist_dead_zone, entry->p2_twist_endpoint, 0, 255);
    entry->checkpoints_enabled = entry->split_vertical = 1;
    entry->widescreen = entry->unknown_26 = 0;
    s32 roll = ship_bios_rand(random);
    entry->track_id = 1;
    entry->speed_class = entry->unknown_0b = entry->unknown_0a = entry->unknown_09 = entry->unknown_07 = 0;
    entry->unknown_0d = entry->unknown_1c = 1;
    entry->race_menu_state = entry->unknown_27 = 0;
    entry->weapons_enabled = 1;
    entry->unknown_29 = 0;
    entry->boot_random_roll = roll % 15;
    strcpy(entry->local_p1_name, first_name);
    strcpy(entry->local_p2_name, second_name);
    ship_challenge_encode(codes, (const u8 *)entry->local_p1_name, codes->p1_name_indices);
    ship_challenge_encode(codes, (const u8 *)entry->local_p2_name, codes->p2_name_indices);
    memset(entry->unknown_54, 0, sizeof entry->unknown_54);
    entry->unknown_54[4] = 1;
    entry->unknown_7d = entry->unknown_7e = 0;
    entry->entrant_count = entry->configured_grid_size = 12;
    memset(entry->unknown_60, 0, sizeof entry->unknown_60);
    memset(entry->unknown_6f, 0, sizeof entry->unknown_6f);
    entry->display_offset_x = 16;
    entry->display_offset_y = 18;
}

void ship_startup_models_load(ShipStartupModels *state)
{
    ShipTextureStore *textures = state->textures;
    state->texture_base = (u16)textures->count;
    ship_texture_unpack(state->batch, state->banks[0]);
    ship_texture_publish_opaque(textures, state->batch);
    state->pulse_base = (s16)(state->texture_base + 2);
    state->pickup_base = (u16)textures->count;
    ship_texture_unpack(state->batch, state->banks[1]);
    ship_texture_publish(textures, state->batch);
    state->random_base = (u16)textures->count;
    state->first = ship_texture_upload_indexed((void *)state->images[0], 1);
    state->second = ship_texture_upload_indexed((void *)state->images[1], 1);
    for (unsigned group = 0; group < 5; ++group) {
        static const unsigned slots[5] = {0, 1, 2, 17, 32};
        s16 texture = 0;
        if (group) {
            texture = textures->count;
            if (group == 1) state->position_base = texture;
            ship_texture_unpack(state->batch, state->banks[group + 1]);
            ship_texture_publish(textures, state->batch);
        }
        state->loader.textures = (const QuadTextureResource *const *)textures->textures;
        state->loader.texture_count = textures->capacity;
        s32 length;
        ObjectHeader *model = ship_model_load(&state->loader, state->models[group].data,
            state->models[group].size, 0, NULL, texture, &length);
        unsigned slot = slots[group];
        state->entries[slot].node = model;
        state->entries[slot].reserved = 0;
        model->transform->parent = state->parent;
        unsigned end = group == 2 ? 17 : group == 3 ? 32 : group == 4 ? 45 : slot + 1;
        for (++slot; slot < end; ++slot) {
            state->entries[slot].node = ship_model_instance_clone(model);
            if (group != 2) {
                state->entries[slot].reserved = 0;
                state->entries[slot].node->transform->parent = state->parent;
            }
        }
        if (state->publish) state->publish(state);
    }
}

void ship_startup_weapons_load(ShipStartupModels *state)
{
    ship_startup_models_load(state);
    for (unsigned i = 0; i < 32; ++i) {
        state->random[i].size = (ship_effect_random(state->rng) & 63) + 1;
        state->random[i].x = (s16)((ship_effect_random(state->rng) & 2047) - 1024);
        state->random[i].y = (s16)(ship_effect_random(state->rng) & 2047);
        state->random[i].z = (s16)((ship_effect_random(state->rng) & 2047) - 1024);
    }
}

void ship_startup_assets_load(ShipStartupAssets *state)
{
    state->root = ship_view_allocate();
    if (!state->root) abort();
    if (state->publish) state->publish(state);
    ship_view_position((ViewObject *)state->root, 0, 0, 0);
    ship_transform_camera_rotation(state->root, 0, 0, 0);
    state->root->parent = ship_view_allocate();
    if (!state->root->parent) abort();
    ship_view_position((ViewObject *)state->root->parent, 0, 0, 0);
    ship_transform_camera_rotation(state->root->parent, 0, 0, 0);
    state->ships = ship_heap_alloc_rear(ship_active_heap, 15 * sizeof *state->ships);
    if (!state->ships) abort();
    if (state->publish) state->publish(state);
    state->markers = ship_heap_alloc_rear(ship_active_heap, 128 * sizeof *state->markers);
    if (!state->markers) abort();
    if (state->publish) state->publish(state);
    state->entries = ship_heap_alloc_rear(ship_active_heap, 92 * sizeof *state->entries);
    if (!state->entries) abort();
    if (state->publish) state->publish(state);
    state->weapons = ship_heap_alloc_rear(ship_active_heap, 30 * sizeof *state->weapons);
    if (!state->weapons) abort();
    if (state->publish) state->publish(state);
    state->models->entries = state->entries;
    state->models->parent = state->root;
    ship_startup_weapons_load(state->models);
    state->route_base = (u16)state->models->textures->count;
    state->route = ship_texture_upload_indexed((void *)state->route_image, 1);
    ship_effect_textures_load(state->models->textures, state->models->batch, state->effect_banks, &state->effects);
    ship_droid_load(state->models->textures, state->models->batch, state->animations,
        state->droid, state->droid_bank, state->droid_model, state->root, &state->droid_base);
    ship_startup_palettes(state->frame);
    state->shadow = ship_shadow_texture(ship_active_heap, state->frame, state->shadow_pixels, 1);
    if (state->publish) state->publish(state);
}
