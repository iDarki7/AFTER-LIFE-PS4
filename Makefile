TITLE       ?= AFTER LIFE: CITY OF SHADOWS
VERSION     ?= 0.1.0
TITLE_ID    ?= AFLS00001
CONTENT_ID  ?= IV0000-AFLS00001_00-CITYOFSHADOWS000
BUILD_DIR   ?= build
DIAGNOSTIC  ?= 0

OO_PS4_TOOLCHAIN ?=
TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
CC          := clang-18
CXX         := clang++-18
LD          := ld.lld-18
PKGTOOL     := $(TOOLCHAIN)/bin/linux/PkgTool.Core
CREATE_FSELF:= $(TOOLCHAIN)/bin/linux/create-fself
CREATE_GP4  := $(TOOLCHAIN)/bin/linux/create-gp4
PKG_DIR     ?= $(BUILD_DIR)/package
CPP_SOURCES := $(shell find src -name '*.cpp' -print | sort)
CPP_OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SOURCES))
CPP_HEADERS := $(shell find src -name '*.hpp' -print | sort)
ELF         := $(BUILD_DIR)/main.elf
EBOOT       := $(PKG_DIR)/eboot.bin
ICON        := $(PKG_DIR)/sce_sys/icon0.png
SFO         := $(PKG_DIR)/sce_sys/param.sfo
RIGHT_SPRX  := $(PKG_DIR)/sce_sys/about/right.sprx
SCE_MODULE_DIR := $(TOOLCHAIN)/samples/piglet/sce_module
SCE_MODULE_NAMES := libc.prx libSceFios2.prx
PKG_MODULES := $(addprefix $(PKG_DIR)/sce_module/,$(SCE_MODULE_NAMES))
ASSET_NAMES := asphalt paving brick limestone glass metal wood shirt trousers shoes skin foliage roadpaint sign
ASSET_FILES := $(addprefix assets/textures/,$(addsuffix .bmp,$(ASSET_NAMES)))
PKG_ASSETS  := $(addprefix $(PKG_DIR)/,$(ASSET_FILES))
ASSET_STAMP := $(BUILD_DIR)/assets/.generated
GP4_FILES   := eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png $(addprefix sce_module/,$(SCE_MODULE_NAMES)) $(ASSET_FILES)
GP4         := $(PKG_DIR)/Project.gp4
PKG         := $(PKG_DIR)/$(CONTENT_ID).pkg

TARGET_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
                -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include \
                -isystem $(TOOLCHAIN)/include/c++/v1 -I$(TOOLCHAIN)/include
CXXFLAGS    := $(TARGET_FLAGS) -D_POSIX_C_SOURCE=200809L -std=c++17 -O2 -Wall -Wextra -fno-exceptions -fno-rtti $(if $(filter 1,$(DIAGNOSTIC)),-DAFTERLIFE_CONTROLLER_DIAGNOSTICS,)
LIBS        := -lSDL2 -lSceUserService -lSceVideoOut -lSceAudioOut \
               -lScePad -lSceSysmodule -lScePigletv2VSH -lkernel -lc++ -lc
LDFLAGS     := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr \
               -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o

.PHONY: all check-toolchain prepare eboot package validate test-engine profile-engine diagnostic clean

all: test-engine validate

diagnostic:
	@test -n "$(TOOLCHAIN)" || { echo 'ERROR: set OO_PS4_TOOLCHAIN before building the controller diagnostic FPKG' >&2; exit 1; }
	$(MAKE) OO_PS4_TOOLCHAIN='$(TOOLCHAIN)' DIAGNOSTIC=1 BUILD_DIR=build/controller-diagnostic \
		PKG_DIR=build/controller-diagnostic/package \
		TITLE='AFTER LIFE CONTROLLER DIAGNOSTIC' TITLE_ID=AFLS00002 \
		CONTENT_ID=IV0000-AFLS00002_00-DS4DIAGNOSTIC000 eboot package validate

check-toolchain:
	@test -n "$(TOOLCHAIN)" || { echo 'ERROR: OO_PS4_TOOLCHAIN is not set' >&2; exit 1; }
	@test -f "$(TOOLCHAIN)/link.x" || { echo "ERROR: missing $(TOOLCHAIN)/link.x" >&2; exit 1; }
	@test -f "$(TOOLCHAIN)/include/SDL2/SDL.h" || { echo 'ERROR: SDL2 headers are missing from the toolchain' >&2; exit 1; }
	@test -f "$(TOOLCHAIN)/lib/libSDL2.a" || { echo 'ERROR: libSDL2.a is missing from the toolchain' >&2; exit 1; }
	@test -x "$(TOOLCHAIN)/bin/linux/create-fself" || { echo 'ERROR: create-fself is missing or not executable' >&2; exit 1; }
	@test -x "$(TOOLCHAIN)/bin/linux/create-gp4" || { echo 'ERROR: create-gp4 is missing or not executable' >&2; exit 1; }
	@test -x "$(PKGTOOL)" || { echo 'ERROR: PkgTool.Core is missing or not executable' >&2; exit 1; }
	@test -f "$(TOOLCHAIN)/samples/piglet/sce_sys/about/right.sprx" || { echo 'ERROR: OpenOrbis right.sprx package asset is missing' >&2; exit 1; }
	@test -s "$(SCE_MODULE_DIR)/libc.prx" || { echo 'ERROR: OpenOrbis libc.prx runtime module is missing' >&2; exit 1; }
	@test -s "$(SCE_MODULE_DIR)/libSceFios2.prx" || { echo 'ERROR: OpenOrbis libSceFios2.prx runtime module is missing' >&2; exit 1; }
	@$(CC) --version | head -n 1
	@$(CXX) --version | head -n 1
	@$(LD) --version | head -n 1
	@echo "OpenOrbis root: $(TOOLCHAIN)"

test-engine: $(ASSET_STAMP)
	@mkdir -p "$(BUILD_DIR)"
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/engine_smoke.cpp \
		src/engine/software_renderer.cpp src/world/city_world.cpp src/world/vehicle_system.cpp -o "$(BUILD_DIR)/engine-smoke"
	"$(BUILD_DIR)/engine-smoke"
	python3 -m unittest tests/test_gp4_directories.py -v

profile-engine: $(ASSET_STAMP)
	@mkdir -p "$(BUILD_DIR)"
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/perf_benchmark.cpp \
		src/engine/software_renderer.cpp src/world/city_world.cpp src/world/vehicle_system.cpp -o "$(BUILD_DIR)/perf-benchmark"
	"$(BUILD_DIR)/perf-benchmark"

HOST_CXX ?= c++

prepare: check-toolchain $(ICON) $(SFO) $(RIGHT_SPRX) $(ASSET_STAMP)

$(ASSET_STAMP): scripts/generate_assets.py
	python3 scripts/generate_assets.py
	@mkdir -p "$(@D)"
	@touch "$@"

$(ASSET_FILES): $(ASSET_STAMP)
	@test -s "$@" || { echo "ERROR: generated city texture is missing: $@" >&2; exit 1; }

$(ICON): scripts/generate_icon.py
	python3 scripts/generate_icon.py "$@"

$(SFO): Makefile
	@mkdir -p "$(@D)"
	$(PKGTOOL) sfo_new "$@"
	$(PKGTOOL) sfo_setentry "$@" APP_TYPE --type Integer --maxsize 4 --value 1
	$(PKGTOOL) sfo_setentry "$@" APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(PKGTOOL) sfo_setentry "$@" ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry "$@" CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(PKGTOOL) sfo_setentry "$@" CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(PKGTOOL) sfo_setentry "$@" DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry "$@" SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry "$@" TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(PKGTOOL) sfo_setentry "$@" TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(PKGTOOL) sfo_setentry "$@" VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

$(RIGHT_SPRX): $(TOOLCHAIN)/samples/piglet/sce_sys/about/right.sprx
	@mkdir -p "$(@D)"
	cp "$<" "$@"

$(PKG_DIR)/sce_module/%.prx: $(SCE_MODULE_DIR)/%.prx
	@mkdir -p "$(@D)"
	cp "$<" "$@"
	test -s "$@"

$(PKG_DIR)/assets/textures/%.bmp: assets/textures/%.bmp $(ASSET_STAMP)
	@mkdir -p "$(@D)"
	cp "$<" "$@"
	test -s "$@"

$(CPP_OBJECTS): $(BUILD_DIR)/%.o: src/%.cpp $(CPP_HEADERS) | check-toolchain
	@mkdir -p "$(@D)"
	$(CXX) $(CXXFLAGS) -c "$<" -o "$@"

$(ELF): $(CPP_OBJECTS) | check-toolchain
	$(LD) $(CPP_OBJECTS) -o "$@" $(LDFLAGS)

$(EBOOT): $(ELF) | check-toolchain
	$(CREATE_FSELF) -in=$(abspath $(ELF)) -out=$(abspath $(PKG_DIR)/main.oelf) \
		--eboot "$(abspath $@)" --paid 0x3800000000000011

eboot: prepare $(EBOOT)

$(GP4): $(EBOOT) $(ICON) $(SFO) $(RIGHT_SPRX) $(PKG_MODULES) $(PKG_ASSETS) scripts/ensure_gp4_directories.py
	cd "$(PKG_DIR)" && "$(CREATE_GP4)" -out=Project.gp4 --content-id=$(CONTENT_ID) --files \
		"$(GP4_FILES)"
	python3 scripts/ensure_gp4_directories.py "$@"
	@grep -Fq 'sce_module/libc.prx' "$@" || { echo 'ERROR: GP4 omits sce_module/libc.prx' >&2; exit 1; }
	@grep -Fq 'sce_module/libSceFios2.prx' "$@" || { echo 'ERROR: GP4 omits sce_module/libSceFios2.prx' >&2; exit 1; }

$(PKG): $(GP4)
	cd "$(PKG_DIR)" && "$(PKGTOOL)" pkg_build Project.gp4 .
	@test -s "$@" || { echo "ERROR: PkgTool did not produce $@" >&2; exit 1; }
	sha256sum "$@" > "$(PKG_DIR)/SHA256SUMS"

package: $(PKG)

validate: $(PKG)
	$(PKGTOOL) pkg_validate "$<"
	rm -rf "$(PKG_DIR)/pkg-inspect"
	$(PKGTOOL) pkg_extract --verbose "$<" "$(PKG_DIR)/pkg-inspect" | tee "$(PKG_DIR)/PKG-ENTRIES.txt"
	@test -s "$(PKG_DIR)/pkg-inspect/uroot/sce_module/libc.prx" || { echo 'ERROR: extracted FPKG omits sce_module/libc.prx under uroot' >&2; exit 1; }
	@test -s "$(PKG_DIR)/pkg-inspect/uroot/sce_module/libSceFios2.prx" || { echo 'ERROR: extracted FPKG omits sce_module/libSceFios2.prx under uroot' >&2; exit 1; }
	@for texture in $(notdir $(ASSET_FILES)); do \
		test -s "$(PKG_DIR)/pkg-inspect/uroot/assets/textures/$$texture" || { echo "ERROR: extracted FPKG omits texture $$texture" >&2; exit 1; }; \
	done
	@test -s "$<"
	@echo "Validated FPKG structure, extracted runtime modules and all city textures: $<"

clean:
	rm -rf build
