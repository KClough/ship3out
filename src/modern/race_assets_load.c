/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_assets.h"
#include "model_loader.h"
#include "ship_abort.h"
#include <string.h>

static ObjectHeader *class_match(ObjectHeader *list, const char prefix[9])
{
    const char *end = memchr(prefix, 0, 9);
    if (!end) abort();
    size_t length = (size_t)(end - prefix);
    for (ObjectHeader *object = list; object; object = object->next)
        if (!strncmp(object->list.name, prefix, length)) return object;
    abort(); /* retail immediately dereferences the missing class match */
}
static void preview_copy(ShipRaceAssets *assets, ObjectHeader *source, int32_t found, unsigned view)
{
    ShipRaceModels *models = assets->models;
    int32_t row = models->preview[view];
    if (row < 0 || row >= 14) abort();
    ObjectHeader *copy = ship_model_chain_copy(ship_temp_heap, source);
    models->models[row * 3] = copy;
    ship_model_palette_remap(&copy->list, assets->texture_bases[found],
                             assets->palette_bases[found], models->textures);
    if (!copy->next || !copy->next->next) abort();
    models->models[row * 3 + 1] = copy->next;
    models->models[row * 3 + 2] = copy->next->next;
}

void ship_race_assets_load(ShipRaceAssets *assets, TransformObject *parent)
{
    ShipRaceModels *models = assets->models;
    ShipTextureStore *textures = models->textures;
    ShipTextureBatch *batch = assets->batch;
    ShipModelLoader loader = {.textures = (const QuadTextureResource *const *)textures->textures,
                              .texture_count = textures->capacity, .embedded_transform = 1};
    models->cockpit_source = NULL;
    for (unsigned j = 0; j < 4; ++j) models->class_chains[j] = NULL;
    for (unsigned cls = 0; cls < 8; ++cls) {
        bool found = false;
        for (unsigned j = 0; j < 4; ++j) if (models->classes[j] == cls) found = true;
        if (found) {
            const void *data = ship_archive_entry(0);
            for (unsigned j = 0; j < 4; ++j) {
                if (models->classes[j] != cls) continue;
                assets->texture_bases[j] = textures->count;
                assets->palette_bases[j] = (int16_t)(uint16_t)textures->alternate_count;
                ship_texture_unpack(batch, data);
                ship_texture_publish_alternate(textures, batch);
                ++textures->palette_bank;
            }
            ship_archive_next();
        } else ship_archive_next();
    }
    int16_t texture_base = 0;
    if (assets->viewed[0] < 0 || assets->viewed[0] >= 15) abort();
    for (unsigned cls = 0; cls < 8; ++cls) {
        if (models->ships[assets->viewed[0]].cls == cls && !models->split) {
            const void *data = ship_archive_entry(0);
            texture_base = textures->count;
            ship_texture_unpack(batch, data);
            ship_texture_publish(textures, batch);
            ship_archive_next();
        } else ship_archive_next();
    }
    assets->model_texture_base = (int16_t)((uint16_t)textures->count + 1u);
    ship_texture_unpack(batch, ship_archive_entry(0));
    ship_texture_publish_opaque(textures, batch);
    ship_archive_next();
    int32_t length;
    ObjectHeader *list = ship_model_load(&loader, NULL, 0, 0, NULL, assets->model_texture_base, &length);
    for (unsigned cls = 0; cls < 8; ++cls) {
        ObjectHeader *match = class_match(list, assets->prefixes[cls]);
        assets->entries[45 + cls].node = match;
        match->transform->parent = parent;
        assets->entries[45 + cls].reserved = 0;
    }
    assets->alternate_texture_base = (int16_t)((uint16_t)textures->count + 1u);
    ship_texture_unpack(batch, ship_archive_entry(0));
    ship_texture_publish_opaque(textures, batch);
    ship_archive_next();
    for (unsigned cls = 0; cls < 8; ++cls) {
        ObjectHeader *source = assets->entries[45 + cls].node;
        ObjectHeader *copy = ship_model_instance_clone(source);
        assets->entries[68 + cls].node = copy;
        int32_t size = ship_model_primitive_bytes(&source->list);
        copy->list.records = ship_heap_alloc_rear(ship_active_heap, (uint32_t)size);
        if (!copy->list.records) abort();
        memcpy(copy->list.records, source->list.records, (size_t)size);
        ship_model_texture_rebase(&copy->list, assets->alternate_texture_base,
                                  assets->model_texture_base, loader.textures, loader.texture_count);
        copy->transform->parent = parent;
        assets->entries[68 + cls].reserved = 0;
    }
    assets->pulse_texture_base = textures->count;
    ship_texture_unpack(batch, ship_archive_entry(0));
    ship_texture_publish(textures, batch);
    ship_archive_next();
    list = ship_model_load(&loader, NULL, 0, 0, NULL, assets->pulse_texture_base, &length);
    for (unsigned cls = 0; cls < 8; ++cls) {
        ObjectHeader *match = class_match(list, assets->prefixes[cls]);
        models->class_pulses[cls] = match;
        match->transform->parent = parent;
    }
    models->marker_source = ship_model_load(&loader, NULL, 0, 0, NULL, 0, &length);
    for (unsigned cls = 0; cls < 8; ++cls) {
        int32_t found = -1;
        for (unsigned j = 0; j < 4; ++j) if (models->classes[j] == cls) found = (int32_t)j;
        if (found != -1) {
            ObjectHeader *model = ship_model_load(&loader, NULL, 0, 0, NULL,
                                                   assets->texture_bases[found], &length);
            for (unsigned j = 0; j < 4; ++j) {
                if (models->classes[j] != cls) continue;
                models->class_chains[j] = model;
                if (models->ships[assets->viewed[0]].cls == cls) preview_copy(assets, model, found, 0);
                if (models->split) {
                    if (assets->viewed[1] < 0 || assets->viewed[1] >= 15) abort();
                    uint8_t selected = models->ships[assets->viewed[0]].cls;
                    if (selected != models->ships[assets->viewed[1]].cls)
                        selected = models->ships[assets->viewed[1]].cls;
                    if (selected == cls) preview_copy(assets, model, found, 1);
                }
            }
        } else ship_archive_next();
    }
    for (unsigned cls = 0; cls < 8; ++cls) {
        if (models->ships[assets->viewed[0]].cls == cls && !models->split) {
            models->cockpit_source = ship_model_load(&loader, NULL, 0, 0, NULL, texture_base, &length);
        } else ship_archive_next();
    }
}
