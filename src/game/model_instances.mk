# Native model ownership operations, verified by check-game-models.
MODEL_INSTANCE_UNITS := model_instance_clone model_pair_bounds model_origin model_primitive_bytes model_chain_attach \
    racer_model_clones model_shade_pulse model_light_pulse model_texture_rebase \
    model_texture_stamp race_cockpit_attach race_models_build model_chain_copy model_palette_remap race_assets_load \
    droid_reset droid_animation_reset
MODEL_INSTANCE_SRCS := $(addprefix src/game/,$(addsuffix .c,$(MODEL_INSTANCE_UNITS)))
MODEL_INSTANCE_OBJS := $(addprefix $(BUILD)/game/model-instances/,$(addsuffix .o,$(MODEL_INSTANCE_UNITS)))
MODEL_INSTANCE_HEADERS := src/game/model_instances.h src/game/race_models.h src/game/race_assets.h src/game/model_loader.h src/game/texture_store.h src/game/model_geometry.h src/game/model_geometry_internal.h \
    src/game/event_orient.h src/game/gte_native.h src/game/heap.h \
    $(PSYZ)/psyz/include/psyz/types.h src/game/types/object_header.h src/game/types/transform_object.h src/game/types/variable_records.h src/game/types/scene.h src/game/types/ship.h src/game/types/view.h src/game/types/quad_texture.h src/game/asset.h \
    src/game/rescue_droid.h src/game/droid_state.h
# check-models links these with their real dependencies: first-match vertices
# (backdrop.a), the GTE rotation (event-orient.a), the racer type (game.a),
# heap, GTE and PSY-Z.
MODEL_INSTANCE_LIBS := $(BUILD)/game/model-instances.a $(BUILD)/game/backdrop.a $(BUILD)/game/event-orient.a $(BUILD)/game/game.a
MODEL_INSTANCE_SANITIZE := $(MODEL_INSTANCE_SRCS) src/game/model_vertices.c src/game/event_orient.c src/game/racer_type_zero.c src/gte.c \
    $(GAME_TEXTURE_SRCS) src/game/texture_upload.c src/game/graphics_state.c

$(MODEL_INSTANCE_OBJS): $(BUILD)/game/model-instances/%.o: src/game/%.c $(MODEL_INSTANCE_HEADERS) src/game/model_instances.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/model-instances.a: $(MODEL_INSTANCE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

all: $(BUILD)/game/model-instances.a
-include $(MODEL_INSTANCE_OBJS:.o=.d)
