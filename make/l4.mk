# L4 dependency and effective build identity, loaded after ordinary rules.
l4_quote = '$(subst ','"'"',$(1))'
L4_RAW_CC := $(CC)
L4_RAW_CLANG := $(CLANG_CC)
L4_SHARED_DIRS := $(foreach v,$(filter CORE_%_DIR KIT_%_DIR VK_RENDERER_DIR VK_RUNTIME_DIR TIMER_HUD_DIR RIGID_SCENE_CORE_DIR,$(.VARIABLES)),$($(v)))
L4_SHARED_ADMISSION := $(shell python3 -B tools/l4_inputs.py $(call l4_quote,$(SHARED_ROOT)) $(foreach d,$(L4_SHARED_DIRS),$(call l4_quote,$(d))))
ifeq ($(strip $(L4_SHARED_ADMISSION)),)
$(error Cannot establish reviewed shared input identity)
endif
export OPTIC_L4_SHARED_ROOT := $(abspath $(SHARED_ROOT))
export OPTIC_L4_LINK_CC := $(L4_RAW_CLANG)
ifeq ($(BUILD_TOOLCHAIN),fisics)
CC := $(FISICS_ENV) python3 -B $(abspath tools/l4_fisics_compile.py) -- $(FISICS_BIN) --overlay=$(FISICS_OVERLAY)
else
CC := python3 -B $(abspath tools/l4_host_compile.py) -- $(L4_RAW_CC)
endif
CLANG_CC := python3 -B $(abspath tools/l4_host_compile.py) -- $(L4_RAW_CLANG)
L4_STAMP := $(BUILD_DIR)/l4-input-identity.json
L4_RULES = $(filter-out %.d,$(MAKEFILE_LIST))
L4_HELPERS := $(filter-out tools/l4_fisics_compile.py,$(wildcard tools/l4_*.py)) $(if $(filter fisics,$(BUILD_TOOLCHAIN)),tools/l4_fisics_compile.py) config/shared-inputs.json
L4_KEYS := $(filter-out MAKEFLAGS MFLAGS GNUMAKEFLAGS,$(sort $(filter %FLAGS %LIBS %FRAMEWORKS %_SRC %_SRCS,$(.VARIABLES))))
L4_OUTPUTS := $(sort $(foreach v,$(filter OBJ TEST_OBJ TEST_DEPS APP_TARGET %_OBJ %_OBJS %_OBJECTS %_BIN %_DEPS,$(.VARIABLES)),$(filter $(BUILD_DIR)/%,$($(v)))))
# Late or literal object families become known through their published graph.
# Bind them on the next invocation, before deciding whether flags/rules changed.
L4_OUTPUTS := $(sort $(L4_OUTPUTS) $(patsubst %.inputs.json,%,$(shell test ! -d "$(BUILD_DIR)" || find "$(BUILD_DIR)" -name '*.inputs.json' -type f)))
.PHONY: l4-force
l4-force:
$(L4_STAMP): l4-force
	@python3 -B tools/l4_build_identity.py --output $@ --compiler $(call l4_quote,$(L4_RAW_CLANG)) $(if $(filter fisics,$(BUILD_TOOLCHAIN)),--compiler $(call l4_quote,$(FISICS_BIN))) --graph-root $(BUILD_DIR) --value $(call l4_quote,PROGRAM_CC=$(L4_RAW_CC)) --value $(call l4_quote,SHARED_ROOT=$(abspath $(SHARED_ROOT))) $(foreach v,$(L4_KEYS),--value $(call l4_quote,$(v)=$($(v)))) $(foreach p,$(L4_RULES) $(L4_HELPERS),--input $(call l4_quote,$(p))) $(foreach p,$(L4_OUTPUTS),--newer-than $(call l4_quote,$(p)))
$(L4_OUTPUTS): $(L4_STAMP)
-include $(shell test ! -d "$(BUILD_DIR)" || find "$(BUILD_DIR)" -name '*.d' -type f)
