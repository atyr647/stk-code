BUILD_DIR=build
include $(N64_INST)/include/n64.mk
# the converted assets (n64 asset pipeline output)
ASSETS ?= /opt/n64data-be

all: ulctest.z64
filesystem/%.wav64: $(ASSETS)/sfx/%.wav64
	@mkdir -p filesystem
	cp $< $@
$(BUILD_DIR)/ulctest.elf: $(BUILD_DIR)/main.o
$(BUILD_DIR)/ulctest.dfs: filesystem/engine_large.wav64 filesystem/engine_small.wav64
ulctest.z64: $(BUILD_DIR)/ulctest.dfs
ulctest.z64: N64_ROM_TITLE = "ulctest"
