# =============================================================================
# Makefile for the hello_sprite sample.
#
# SCAFFOLDING: the engine creates this file once, if it is missing. After that
# it belongs to you. Build from the devkitPro MSYS2 shell (it sets DEVKITPRO
# and DEVKITARM):   make          -> hello_sprite.gba
#                   make clean    -> deletes build/ and the ROM
#
# What happens, step by step:
#   1. every .cpp file (yours, generated/, the engine runtime) -> .o object file
#   2. all .o files + the GBA start-up code (gba.specs) -> .elf program
#   3. .elf -> .gba: objcopy keeps only the raw bytes the GBA executes
#   4. gbafix writes the ROM header (title, checksum) a real GBA checks at boot
# =============================================================================

TARGET      := hello_sprite
GAME_TITLE  := HELLOSPRITE
GBE_RUNTIME ?= ../../runtime
BUILD       := build

ifeq ($(strip $(DEVKITARM)),)
$(error DEVKITARM is not set. Build from the devkitPro MSYS2 shell)
endif

PREFIX  := $(DEVKITARM)/bin/arm-none-eabi-
CXX     := $(PREFIX)g++
OBJCOPY := $(PREFIX)objcopy
GBAFIX  := $(DEVKITPRO)/tools/bin/gbafix

# The GBA CPU is an ARM7TDMI. "Thumb" code uses 16-bit instructions, which run
# faster from the cartridge (its bus is 16 bits wide) and take less space.
ARCH := -mthumb -mthumb-interwork -mcpu=arm7tdmi -mtune=arm7tdmi

# Engine rules (D-008): no exceptions, no RTTI. -ffunction/data-sections plus
# --gc-sections lets the linker drop every function the game never calls.
CXXFLAGS := $(ARCH) -std=c++20 -O2 -Wall -Wextra \
            -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
            -I$(GBE_RUNTIME)/include -Igenerated -MMD -MP
LDFLAGS  := $(ARCH) -specs=gba.specs -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(TARGET).map

# Engine modules used by this game.
RUNTIME_SOURCES := $(GBE_RUNTIME)/src/core/core.cpp \
                   $(GBE_RUNTIME)/src/sprites/sprites.cpp

SOURCES := main.cpp $(wildcard generated/*.cpp) $(wildcard scripts/*.cpp)
OBJECTS := $(SOURCES:%.cpp=$(BUILD)/%.o) \
           $(patsubst $(GBE_RUNTIME)/src/%.cpp,$(BUILD)/runtime/%.o,$(RUNTIME_SOURCES))

.PHONY: all clean
all: $(TARGET).gba

$(TARGET).gba: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
	$(GBAFIX) $@ -t$(GAME_TITLE)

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

# Header dependencies written by -MMD: rebuild a .cpp when a header it uses changes.
-include $(OBJECTS:.o=.d)
