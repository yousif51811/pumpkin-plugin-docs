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

# Examples that include the wasi:http helpers also compile and link the
# vendored bindings in ../vendor/wasihttp/. (The helpers live in common/.)
VENDOR := ../vendor/wasihttp
HTTP_C_SRCS   := $(shell grep -l 'http_c.h' $(SC_C_SRCS) 2>/dev/null || true)
HTTP_CXX_SRCS := $(shell grep -l 'http_cpp.hpp' $(SC_CXX_SRCS) 2>/dev/null || true)

HTTP_C_FLAGS   := -I$(VENDOR)/c
HTTP_C_EXTRA   := $(VENDOR)/c/wasihttp.c $(VENDOR)/c/wasihttp_component_type.o
HTTP_CXX_FLAGS := -I$(VENDOR)/cpp
HTTP_CXX_EXTRA := $(VENDOR)/cpp/wasihttp.cpp $(VENDOR)/cpp/wasihttp_component_type.o

.PHONY: all clean

all: $(TARGETS)

$(BUILD)/c/%.wasm: c/%/main.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(C_LIB) $< -o $@ $(LDFLAGS)

$(BUILD)/cpp/%.wasm: cpp/%/main.cpp | $(BUILD)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CXX_LIB) $< -o $@ $(LDFLAGS)

$(BUILD)/scenarios/c/%.wasm: scenarios/c/%.c common/http_c.h $(HTTP_C_EXTRA) | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(if $(filter scenarios/c/$*.c,$(HTTP_C_SRCS)),$(HTTP_C_FLAGS) $(HTTP_C_EXTRA)) $< $(C_LIB) -o $@ $(LDFLAGS)

$(BUILD)/scenarios/cpp/%.wasm: scenarios/cpp/%.cpp common/http_cpp.hpp $(HTTP_CXX_EXTRA) | $(BUILD)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(if $(filter scenarios/cpp/$*.cpp,$(HTTP_CXX_SRCS)),$(HTTP_CXX_FLAGS) $(HTTP_CXX_EXTRA)) $< $(CXX_LIB) -o $@ $(LDFLAGS)

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
