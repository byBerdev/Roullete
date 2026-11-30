.SUFFIXES:
.DEFAULT_GOAL := all

ifeq ($(strip $(DEVKITPRO)),)
$(error Set DEVKITPRO and use the devkitPro shell)
endif

DEVKITARM ?= $(DEVKITPRO)/devkitARM
export DEVKITARM
export PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)
include $(DEVKITARM)/3ds_rules

TARGET := Roullete-English
MAKEROM ?= makerom
BUILD := build
PICAGL ?= $(CURDIR)/vendor/picaGL
PICAGL := $(abspath $(PICAGL))

APP_TITLE := Roullete (EN)
APP_DESCRIPTION := 11v11 3D football
APP_AUTHOR := ByBerdev
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -std=gnu17 -O2 -g -Wall -Wextra -Wshadow -mword-relocations \
          -ffunction-sections -fdata-sections $(ARCH) -D__3DS__ $(INCLUDE)
ASFLAGS := $(ARCH)
LDFLAGS := -specs=3dsx.specs $(ARCH) -Wl,--gc-sections
LIBS := -lpicaGL -lcitro3d -lctru -lm

ifneq ($(notdir $(CURDIR)),$(BUILD))

export OUTPUT := $(CURDIR)/$(TARGET)
export APP_ICON := $(CURDIR)/art/icon.png
export VPATH := $(CURDIR)/source $(CURDIR)/shaders
export DEPSDIR := $(CURDIR)/$(BUILD)
export INCLUDE := -I$(CURDIR)/include -I$(CURDIR)/$(BUILD) \
                  -I$(PICAGL)/include -I$(PICAGL)/source -I$(CTRULIB)/include
export LIBPATHS := -L$(PICAGL)/lib -L$(CTRULIB)/lib
export PICAGL
export _3DSXFLAGS := --smdh=$(OUTPUT).smdh --romfs=$(CURDIR)/romfs
export ROMFS_FILES := $(wildcard $(CURDIR)/romfs/*)

.PHONY: all clean deps cia $(BUILD)
all: $(BUILD)

cia: $(BUILD)
	"$(MAKEROM)" -f cia -o "$(OUTPUT).cia" -rsf packaging/Roullete.rsf \
		"-DROMFS=$(CURDIR)/romfs" -target t -desc app:4 -minor 1 \
		-elf "$(OUTPUT).elf" -icon "$(OUTPUT).smdh" -banner art/home-banner.bnr

deps:
	bash tools/get_picagl.sh "$(PICAGL)"

$(PICAGL)/lib/libpicaGL.a:
	@test -f "$(PICAGL)/Makefile" || { echo "Run make deps to download picaGL."; exit 1; }
	+$(MAKE) --no-print-directory -C "$(PICAGL)"

$(BUILD): $(PICAGL)/lib/libpicaGL.a
	@mkdir -p $@
	+$(MAKE) --no-print-directory -C $@ -f $(CURDIR)/Makefile

clean:
	rm -rf "$(BUILD)" "$(TARGET).3dsx" "$(TARGET).cia" "$(TARGET).elf" "$(TARGET).smdh"

else

LD := $(CC)
OFILES := $(patsubst %.c,%.o,$(notdir $(wildcard ../source/*.c))) surface.shbin.o

.PHONY: all
all: $(OUTPUT).3dsx

$(OUTPUT).3dsx: $(OUTPUT).elf $(OUTPUT).smdh $(ROMFS_FILES)
$(OUTPUT).elf: $(OFILES) $(PICAGL)/lib/libpicaGL.a
draw.o: surface_shbin.h
surface_shbin.h: surface.shbin.o

%.shbin.o: %.v.pica
	picasso -o $*.shbin $<
	bin2s $*.shbin | $(AS) -o $@
	@printf 'extern const unsigned char %s_shbin[];\nextern const unsigned int %s_shbin_size;\n' '$*' '$*' > $*_shbin.h

-include $(OFILES:.o=.d)

endif
