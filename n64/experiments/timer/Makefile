BUILD_DIR=build
include $(N64_INST)/include/n64.mk
all: timertest.z64
$(BUILD_DIR)/timertest.elf: $(BUILD_DIR)/main.o
timertest.z64: N64_ROM_TITLE = "timertest"
-include $(wildcard $(BUILD_DIR)/*.d)
