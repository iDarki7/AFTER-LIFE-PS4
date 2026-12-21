TITLE       := AFTER LIFE: CITY OF SHADOWS
VERSION     := 0.1.0
TITLE_ID    := AFLS00001
CONTENT_ID  := IV0000-AFLS00001_00-CITYOFSHADOWS000

OO_PS4_TOOLCHAIN ?=
TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
CC          := clang-18
CXX         := clang++-18
LD          := ld.lld-18
PKGTOOL     := $(TOOLCHAIN)/bin/linux/PkgTool.Core
CREATE_FSELF:= $(TOOLCHAIN)/bin/linux/create-fself
CREATE_GP4  := $(TOOLCHAIN)/bin/linux/create-gp4
PKG_DIR     := build/package
OBJECT      := build/main.o
ELF         := build/main.elf
EBOOT       := $(PKG_DIR)/eboot.bin
ICON        := $(PKG_DIR)/sce_sys/icon0.png
SFO         := $(PKG_DIR)/sce_sys/param.sfo
RIGHT_SPRX  := $(PKG_DIR)/sce_sys/about/right.sprx
SCE_MODULE_DIR := $(TOOLCHAIN)/samples/piglet/sce_module
SCE_MODULE_NAMES := libc.prx libSceFios2.prx
PKG_MODULES := $(addprefix $(PKG_DIR)/sce_module/,$(SCE_MODULE_NAMES))
GP4_FILES   := eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png $(addprefix sce_module/,$(SCE_MODULE_NAMES))
GP4         := $(PKG_DIR)/Project.gp4
PKG         := $(PKG_DIR)/$(CONTENT_ID).pkg

TARGET_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
                -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include \
                -isystem $(TOOLCHAIN)/include/c++/v1 -I$(TOOLCHAIN)/include
CXXFLAGS    := $(TARGET_FLAGS) -D_POSIX_C_SOURCE=200809L -std=c++17 -O2 -Wall -Wextra -fno-exceptions -fno-rtti
LIBS        := -lSDL2 -lSceUserService -lSceVideoOut -lSceAudioOut \
               -lScePad -lSceSysmodule -lkernel -lc++ -lc
LDFLAGS     := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr \
               -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o

.PHONY: all check-toolchain prepare eboot package validate clean

all: validate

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

prepare: check-toolchain $(ICON) $(SFO) $(RIGHT_SPRX)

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

$(OBJECT): src/main.cpp | check-toolchain
	@mkdir -p "$(@D)"
	$(CXX) $(CXXFLAGS) -c "$<" -o "$@"

$(ELF): $(OBJECT) check-toolchain
	$(LD) "$<" -o "$@" $(LDFLAGS)

$(EBOOT): $(ELF) | check-toolchain
	$(CREATE_FSELF) -in=$(abspath $(ELF)) -out=$(abspath $(PKG_DIR)/main.oelf) \
		--eboot "$(abspath $@)" --paid 0x3800000000000011

eboot: prepare $(EBOOT)

$(GP4): $(EBOOT) $(ICON) $(SFO) $(RIGHT_SPRX) $(PKG_MODULES)
	cd "$(PKG_DIR)" && "$(CREATE_GP4)" -out=Project.gp4 --content-id=$(CONTENT_ID) --files \
		"$(GP4_FILES)"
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
	@test -s "$<"
	@echo "Validated package structure and extracted runtime modules: $<"

clean:
	rm -rf build
