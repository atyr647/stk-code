BUILD_DIR=build
include $(N64_INST)/include/n64.mk
all: dmatest.z64
$(BUILD_DIR)/dmatest.elf: $(BUILD_DIR)/main.o
dmatest.z64: N64_ROM_TITLE = "dmatest"
