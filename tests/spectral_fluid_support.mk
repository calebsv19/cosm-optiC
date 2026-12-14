# Isolated VF3D film check without the full headless executable.
.PHONY: test-spectral-fluid-support
test-spectral-fluid-support: $(BUILD_DIR)/tests/spectral_fluid_support_test
	@$<

$(BUILD_DIR)/tests/spectral_fluid_support_test: tests/spectral_fluid_support_test.c \
  include/render/runtime_thin_layer.h src/import/particle_thin_layer.h \
  src/render/runtime_spectral_volume_internal.h src/render/runtime_spectral_volume_field.c \
  src/render/runtime_spectral_volume.c src/render/runtime_spectral_pencil.c \
  src/render/runtime_spectral_reconstruction.c src/render/runtime_spectral_reconstruction_domain.c \
  src/render/runtime_spectral_direct_scatter.c src/render/runtime_volume_3d.c \
  src/render/runtime_volume_3d_transform.c src/render/runtime_volume_3d_sampling.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SUPPORT_TEST_FLAGS) -ffunction-sections -fdata-sections $(filter %.c,$^) -o $@ \
		$(if $(filter Darwin,$(UNAME_S)),-Xlinker -dead_strip,-Xlinker --gc-sections) $(LDFLAGS)
