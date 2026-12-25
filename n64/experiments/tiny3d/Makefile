T3D ?= 0
T3DDIR ?= $(HOME)/tiny3d   # a built clone of github.com/HailToDodongo/tiny3d
BUILD_DIR = build$(T3D)
include $(N64_INST)/include/n64.mk
N64_CFLAGS += -I$(T3DDIR)/src -DT3D=$(T3D) -O2 -Wno-error
all: test$(T3D).z64
$(BUILD_DIR)/test.dfs: filesystem/frame.bin
	@mkdir -p $(BUILD_DIR)
	$(N64_MKDFS) $@ filesystem >/dev/null
$(BUILD_DIR)/test$(T3D).elf: $(BUILD_DIR)/main.o $(T3DDIR)/build/libt3d.a
test$(T3D).z64: $(BUILD_DIR)/test.dfs
$(BUILD_DIR)/main.o: main.c
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(CFLAGS) -o $@ main.c
