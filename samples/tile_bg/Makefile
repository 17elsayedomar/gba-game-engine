# =============================================================================
# Makefile for the tile_bg project.
#
# SCAFFOLDING: the engine creates this file once, if it is missing. After that
# it belongs to you. Build from the devkitPro MSYS2 shell (it sets DEVKITPRO
# and DEVKITARM), or with "gbe build":
#                   make          -> tile_bg.gba
#                   make clean    -> deletes build/ and the ROM
# =============================================================================

TARGET      := tile_bg
GBE_RUNTIME ?= ../../runtime
BUILD       := build

ifeq ($(strip $(DEVKITARM)),)
$(error DEVKITARM is not set. Build from the devkitPro MSYS2 shell)
endif

ifeq ($(wildcard generated/gen_build.mk),)
$(error generated/gen_build.mk is missing. Run "gbe generate" first)
endif
include generated/gen_build.mk

PREFIX  := $(DEVKITARM)/bin/arm-none-eabi-
CXX     := $(PREFIX)g++
OBJCOPY := $(PREFIX)objcopy
GBAFIX  := $(DEVKITPRO)/tools/bin/gbafix

ARCH := -mthumb -mthumb-interwork -mcpu=arm7tdmi -mtune=arm7tdmi

CXXFLAGS := $(ARCH) -std=c++20 -O2 -Wall -Wextra \
            -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
            -I$(GBE_RUNTIME)/include -Igenerated -MMD -MP
LDFLAGS  := $(ARCH) -specs=gba.specs -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(TARGET).map

SOURCES := main.cpp $(wildcard generated/*.cpp) $(wildcard scripts/*.cpp)
GBE_RUNTIME_SOURCES := $(foreach m,$(GBE_RUNTIME_MODULES),$(wildcard $(GBE_RUNTIME)/src/$(m)/*.cpp))
OBJECTS := $(SOURCES:%.cpp=$(BUILD)/%.o) \
           $(patsubst $(GBE_RUNTIME)/src/%.cpp,$(BUILD)/runtime/%.o,$(GBE_RUNTIME_SOURCES))

.PHONY: all clean
all: $(TARGET).gba

$(TARGET).gba: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
	$(GBAFIX) $@ -t$(GBE_ROM_TITLE)

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/runtime/%.o: $(GBE_RUNTIME)/src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD) $(TARGET).gba

-include $(OBJECTS:.o=.d)
