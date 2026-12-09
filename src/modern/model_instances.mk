# Native model ownership operations, verified by check-modern-models.
MODEL_INSTANCE_UNITS := model_instance_clone model_pair_bounds model_origin model_primitive_bytes model_chain_attach \
    racer_model_clones model_shade_pulse model_light_pulse model_texture_rebase \
    model_texture_stamp race_cockpit_attach race_models_build model_chain_copy model_palette_remap race_assets_load \
    droid_reset droid_animation_reset
MODEL_INSTANCE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODEL_INSTANCE_UNITS)))
MODEL_INSTANCE_OBJS := $(addprefix $(BUILD)/modern/model-instances/,$(addsuffix .o,$(MODEL_INSTANCE_UNITS)))
MODEL_INSTANCE_HEADERS := src/modern/model_instances.h src/modern/race_models.h src/modern/race_assets.h src/modern/model_loader.h src/modern/texture_store.h src/modern/model_geometry.h src/modern/model_geometry_internal.h \
    src/modern/event_orient.h src/modern/gte_native.h src/modern/heap.h \
    $(PSYZ)/psyz/include/psyz/types.h src/modern/game/object_header.h src/modern/game/transform_object.h src/modern/game/variable_records.h src/modern/game/scene.h src/modern/game/ship.h src/modern/game/view.h src/modern/game/quad_texture.h src/modern/asset.h \
    src/modern/rescue_droid.h src/modern/droid_state.h
# check-models links these with their real dependencies: first-match vertices
# (backdrop.a), the GTE rotation (event-orient.a), the racer type (game.a),
# heap, GTE and PSY-Z.
MODEL_INSTANCE_LIBS := $(BUILD)/modern/model-instances.a $(BUILD)/modern/backdrop.a $(BUILD)/modern/event-orient.a $(BUILD)/modern/game.a
MODEL_INSTANCE_SANITIZE := $(MODEL_INSTANCE_SRCS) src/modern/model_vertices.c src/modern/event_orient.c src/modern/racer_type_zero.c src/gte.c \
    $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c

$(MODEL_INSTANCE_OBJS): $(BUILD)/modern/model-instances/%.o: src/modern/%.c $(MODEL_INSTANCE_HEADERS) src/modern/model_instances.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/model-instances.a: $(MODEL_INSTANCE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

all: $(BUILD)/modern/model-instances.a
-include $(MODEL_INSTANCE_OBJS:.o=.d)
