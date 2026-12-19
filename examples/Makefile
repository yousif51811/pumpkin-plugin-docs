# Builds every example in this folder into a WebAssembly plugin.
#
#   make                        build everything into build/
#   make WASI_SDK_PATH=...      use a different wasi-sdk (default: ~/opt/wasi-sdk-34.0-x86_64-linux)
#   make PUMPKIN_API_DIR=...    use a different pumpkin-api (default: ~/opt/pumpkin-api)
#   make clean                  delete build/
#
# Requires wasi-sdk 34 (the wasm32-wasip3-clang compilers). Newer SDKs enable
# cooperative threading, which Pumpkin 0.3.x cannot load yet.

WASI_SDK_PATH  ?= $(HOME)/opt/wasi-sdk-34.0-x86_64-linux
PUMPKIN_API_DIR ?= $(HOME)/opt/pumpkin-api

CC  := $(WASI_SDK_PATH)/bin/wasm32-wasip3-clang
CXX := $(WASI_SDK_PATH)/bin/wasm32-wasip3-clang++

INCLUDE   := -I$(PUMPKIN_API_DIR)/include
C_LIB     := $(PUMPKIN_API_DIR)/lib/libpumpkin-api.a
CXX_LIB   := $(PUMPKIN_API_DIR)/lib/libpumpkin-api-cpp.a

CFLAGS    := -Oz $(INCLUDE)
CXXFLAGS  := -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions $(INCLUDE)
LDFLAGS   := -mexec-model=reactor

BUILD := build

C_SRCS    := $(wildcard c/*/main.c)
CXX_SRCS  := $(wildcard cpp/*/main.cpp)
SC_C_SRCS := $(wildcard scenarios/c/*.c)
SC_CXX_SRCS := $(wildcard scenarios/cpp/*.cpp)

C_TARGETS   := $(patsubst c/%/main.c,$(BUILD)/c/%.wasm,$(C_SRCS))
CXX_TARGETS := $(patsubst cpp/%/main.cpp,$(BUILD)/cpp/%.wasm,$(CXX_SRCS))
SC_C_TARGETS   := $(patsubst scenarios/c/%.c,$(BUILD)/scenarios/c/%.wasm,$(SC_C_SRCS))
SC_CXX_TARGETS := $(patsubst scenarios/cpp/%.cpp,$(BUILD)/scenarios/cpp/%.wasm,$(SC_CXX_SRCS))

TARGETS := $(C_TARGETS) $(CXX_TARGETS) $(SC_C_TARGETS) $(SC_CXX_TARGETS)

.PHONY: all clean

all: $(TARGETS)

$(BUILD)/c/%.wasm: c/%/main.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(C_LIB) $< -o $@ $(LDFLAGS)

$(BUILD)/cpp/%.wasm: cpp/%/main.cpp | $(BUILD)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CXX_LIB) $< -o $@ $(LDFLAGS)

$(BUILD)/scenarios/c/%.wasm: scenarios/c/%.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(C_LIB) $< -o $@ $(LDFLAGS)

$(BUILD)/scenarios/cpp/%.wasm: scenarios/cpp/%.cpp | $(BUILD)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CXX_LIB) $< -o $@ $(LDFLAGS)

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
