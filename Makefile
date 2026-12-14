GAME_VERSION ?= EMERALD
TITLE        ?= POKEMON EMER
GAME_CODE    ?= BPEE
BUILD_NAME   ?= emerald
MAP_VERSION  ?= emerald

ifeq (firered, $(or $(BUILD), $(MAKECMDGOALS)))
    GAME_VERSION    := FIRERED
    TITLE           := POKEMON FIRE
    GAME_CODE       := BPRE
    BUILD_NAME      := firered
    MAP_VERSION     := firered
else
ifeq (leafgreen, $(or $(BUILD), $(MAKECMDGOALS)))
    GAME_VERSION    := LEAFGREEN
    TITLE           := POKEMON LEAF
    GAME_CODE       := BPGE
    BUILD_NAME      := leafgreen
    MAP_VERSION     := firered
endif
endif

# GBA rom header
MAKER_CODE  := 01
REVISION    := 0
KEEP_TEMPS  ?= 0

# `File name`.gba
FILE_NAME := poke$(BUILD_NAME)
BUILD_DIR := build

# Compares the ROM to a checksum of the original - only makes sense using when non-modern
COMPARE     ?= 0
# Executes the Test Runner System that checks that all mechanics work as expected
TEST         ?= 0
# Enables -fanalyzer C flag to analyze in depth potential UBs
ANALYZE      ?= 0
# Count unused warnings as errors. Used by RH-Hideout's repo
UNUSED_ERROR ?= 0
# Count deprecated warnings as errors. Used by RH-Hideout's repo
DEPRECATED_ERROR ?= 0
# Adds -Og and -g flags, which optimize the build for debugging and include debug info respectively
DEBUG        ?= 0
# Adds -flto flag, which increases link time but results in a more efficient binary (especially in audio processing)
LTO          ?= 0
# Makes an optimized build for release, also enabling NDEBUG macro and disabling other debugging features
# Enables LTO by default, but can be changed in the config.mk file
RELEASE      ?= 0

ifeq (compare,$(MAKECMDGOALS))
  COMPARE := 1
endif
ifeq (check,$(MAKECMDGOALS))
  TEST := 1
endif
ifeq (debug,$(MAKECMDGOALS))
  DEBUG := 1
endif
ifneq (,$(filter release tidyrelease,$(MAKECMDGOALS)))
  RELEASE := 1
endif

include config.mk

# Default make rule
all: rom

# Toolchain selection
TOOLCHAIN := $(DEVKITARM)
# don't use dkP's base_tools anymore
# because the redefinition of $(CC) conflicts
# with when we want to use $(CC) to preprocess files
# thus, manually create the variables for the bin
# files, or use arm-none-eabi binaries on the system
# if dkP is not installed on this system
ifneq (,$(TOOLCHAIN))
  ifneq ($(wildcard $(TOOLCHAIN)/bin),)
    export PATH := $(TOOLCHAIN)/bin:$(PATH)
  endif
endif

PREFIX := arm-none-eabi-
OBJCOPY := $(PREFIX)objcopy
OBJDUMP := $(PREFIX)objdump
AS := $(PREFIX)as
LD := $(PREFIX)ld

EXE :=
ifeq ($(OS),Windows_NT)
  EXE := .exe
endif

CPP := $(PREFIX)cpp

ifeq ($(RELEASE),1)
	FILE_NAME := $(FILE_NAME)-release
endif

ROM_NAME := $(FILE_NAME).gba
OBJ_DIR_NAME := $(BUILD_DIR)/$(BUILD_NAME)
OBJ_DIR_NAME_TEST := $(BUILD_DIR)/$(BUILD_NAME)-test
OBJ_DIR_NAME_DEBUG := $(BUILD_DIR)/$(BUILD_NAME)-debug
OBJ_DIR_NAME_RELEASE := $(BUILD_DIR)/$(BUILD_NAME)-release
ASSETS_DIR_NAME := $(BUILD_DIR)/assets

ELF_NAME := $(ROM_NAME:.gba=.elf)
MAP_NAME := $(ROM_NAME:.gba=.map)
TESTELF := $(ROM_NAME:.gba=-test.elf)
HEADLESSELF := $(ROM_NAME:.gba=-test-headless.elf)

# Pick our active variables
ROM := $(ROM_NAME)
ifeq ($(TESTELF),$(MAKECMDGOALS))
  TEST := 1
endif
ifeq ($(TEST), 0)
  OBJ_DIR := $(OBJ_DIR_NAME)
else
  OBJ_DIR := $(OBJ_DIR_NAME_TEST)
endif
ifeq ($(DEBUG),1)
  OBJ_DIR := $(OBJ_DIR_NAME_DEBUG)
endif
ifeq ($(RELEASE),1)
  OBJ_DIR := $(OBJ_DIR_NAME_RELEASE)
endif
ELF := $(ROM:.gba=.elf)
MAP := $(ROM:.gba=.map)
SYM := $(ROM:.gba=.sym)

# Commonly used directories
C_SUBDIR = src
ASM_SUBDIR = asm
DATA_SRC_SUBDIR = src/data
DATA_ASM_SUBDIR = data
MID_SUBDIR = sound/songs/midi
TEST_SUBDIR = test

C_BUILDDIR = $(OBJ_DIR)/$(C_SUBDIR)
ASM_BUILDDIR = $(OBJ_DIR)/$(ASM_SUBDIR)
DATA_ASM_BUILDDIR = $(OBJ_DIR)/$(DATA_ASM_SUBDIR)
MID_BUILDDIR = $(OBJ_DIR)/$(MID_SUBDIR)
TEST_BUILDDIR = $(OBJ_DIR)/$(TEST_SUBDIR)

SHELL := bash -o pipefail

# Set flags for tools
ASFLAGS := -mcpu=arm7tdmi -march=armv4t -meabi=5 --defsym MODERN=1 --defsym $(GAME_VERSION)=1

INCLUDE_DIRS := include
INCLUDE_CPP_ARGS := $(INCLUDE_DIRS:%=-iquote %)
INCLUDE_SCANINC_ARGS := $(INCLUDE_DIRS:%=-I %)

ifeq ($(DEBUG),1)
O_LEVEL ?= g
else
O_LEVEL ?= 2
endif
CPPFLAGS := $(INCLUDE_CPP_ARGS) -Wno-trigraphs -DMODERN=1 -DTESTING=$(TEST) -D$(GAME_VERSION) -std=gnu17
ifneq ($(POKEDEX_TEXT_STYLE),)
CPPFLAGS += -DP_POKEDEX_TEXT_STYLE=$(POKEDEX_TEXT_STYLE)
endif
ifeq ($(RELEASE),1)
	override CPPFLAGS += -DRELEASE
	ifeq ($(USE_LTO_ON_RELEASE),1)
		LTO := 1
	endif
endif
ARMCC := $(PREFIX)gcc
PATH_ARMCC := PATH="$(PATH)" $(ARMCC)
CC1 := $(shell $(PATH_ARMCC) --print-prog-name=cc1) -quiet

override CFLAGS += -mthumb -mthumb-interwork -O$(O_LEVEL) -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -Wimplicit-fallthrough -Wno-pointer-to-int-cast -std=gnu17 -Werror -Wall -Wno-strict-aliasing -Wno-attribute-alias -Woverride-init -Wnonnull -Wenum-conversion

ifneq ($(LTO),0)
  ifneq ($(TEST),1)
    override CFLAGS += -flto=auto -fno-fat-lto-objects -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections
  endif
endif

ifeq ($(ANALYZE),1)
  override CFLAGS += -fanalyzer
endif
# Only throw an error for unused elements if its RH-Hideout's repo
ifeq ($(UNUSED_ERROR),0)
  ifneq ($(GITHUB_REPOSITORY_OWNER),rh-hideout)
    override CFLAGS += -Wno-error=unused-variable -Wno-error=unused-const-variable -Wno-error=unused-parameter -Wno-error=unused-function -Wno-error=unused-but-set-parameter -Wno-error=unused-but-set-variable -Wno-error=unused-value -Wno-error=unused-local-typedefs
  endif
endif

ifeq ($(DEPRECATED_ERROR),0)
  ifneq ($(GITHUB_REPOSITORY_OWNER),rh-hideout)
    override CFLAGS += -Wno-error=deprecated-declarations
  endif
endif

LIBPATH := -L "$(dir $(shell $(PATH_ARMCC) -mthumb -print-file-name=libgcc.a))" -L "$(dir $(shell $(PATH_ARMCC) -mthumb -print-file-name=libnosys.a))" -L "$(dir $(shell $(PATH_ARMCC) -mthumb -print-file-name=libc.a))"
LIB := $(LIBPATH) -lc -lnosys -lgcc -L../../libagbsyscall -lagbsyscall
# Enable debug info if set
ifeq ($(DINFO),1)
  override CFLAGS += -g
else
  ifeq ($(DEBUG),1)
    override CFLAGS += -g
  endif
endif

ifeq ($(NOOPT),1)
override CFLAGS := $(filter-out -O1 -Og -O2,$(CFLAGS))
override CFLAGS += -O0
endif

# This warning is spurious at low optimization levels
ifneq ($(filter -O0 -O1 -Og,$(CFLAGS)),)
override CFLAGS += -Wno-error=maybe-uninitialized
endif

# Variable filled out in other make files
AUTO_GEN_TARGETS :=
include make_tools.mk

BUILD_GENERATED_DIR := $(BUILD_DIR)/generated
# The ROM the extracted assets (build/extracted_*) come from: the Japanese Emerald ROM (baserom.gba) for
# Emerald; a Japanese FireRed or LeafGreen ROM (baserom_fr.gba / baserom_lg.gba) for FireRed and LeafGreen,
# which then needs no Emerald ROM (tools/extract_frlg_assets.py). See docs/how_to_build_frlg_jp.md.
FRLG_EDITION ?= $(BUILD_NAME)
ifeq ($(MAP_VERSION),firered)
  ASSET_SOURCE := frlg
  BASEROM := $(shell python3 $(TOOLS_DIR)/check_baserom_frlg.py --prefer $(FRLG_EDITION) --print-path)
  BASEROM_REQUIRED_MESSAGE := 日本版ファイアレッドROMを baserom_fr.gba、または日本版リーフグリーンROMを baserom_lg.gba としてプロジェクトルートに配置してください
else
  ASSET_SOURCE := bpej
  BASEROM := baserom.gba
  BASEROM_REQUIRED_MESSAGE := 日本版エメラルドROMをプロジェクトルートに baserom.gba として配置してください
endif
FRLG_ASSET_PROBES := $(TOOLS_DIR)/data/frlg_asset_probes.json
BPEJ_VERIFIED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_verified.ok
BPEJ_EXTRACTED_SOUND_DIR := $(BUILD_DIR)/extracted_sound
BPEJ_SOUND_MANIFEST := $(TOOLS_DIR)/data/bpej_sound_manifest.json
BPEJ_SOUND_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_sound_extracted.ok
BPEJ_POKEDEX_SYMBOLS := symbols/bpej/pokedex/symbols.jsonl
BPEJ_POKEDEX_MANIFEST := $(BUILD_GENERATED_DIR)/bpej_pokedex_manifest.json
BPEJ_EXTRACTED_POKEDEX_DIR := $(BUILD_DIR)/extracted_pokedex
BPEJ_POKEDEX_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_pokedex_extracted.ok
BPEJ_BATTLE_BACKGROUND_SYMBOLS := symbols/bpej/battle_backgrounds/symbols.jsonl
BPEJ_BATTLE_BACKGROUND_MANIFEST := $(BUILD_GENERATED_DIR)/bpej_battle_backgrounds_manifest.json
BPEJ_EXTRACTED_BATTLE_BACKGROUND_DIR := $(BUILD_DIR)/extracted_battle_backgrounds
BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_battle_backgrounds_extracted.ok
BPEJ_BATTLE_BACKGROUND_CUSTOM_INPUTS := $(wildcard graphics/custom/bpej/battle_backgrounds/*/*)
BPEJ_CONTEST_MANIFEST := $(TOOLS_DIR)/data/bpej_contest_manifest.json
BPEJ_EXTRACTED_CONTEST_DIR := $(BUILD_DIR)/extracted_contest
BPEJ_CONTEST_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_contest_extracted.ok
BPEJ_INTRO_MANIFEST := $(TOOLS_DIR)/data/bpej_intro_manifest.json
BPEJ_EXTRACTED_INTRO_DIR := $(BUILD_DIR)/extracted_intro
BPEJ_INTRO_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_intro_extracted.ok
BPEJ_POKENAV_MANIFEST := $(TOOLS_DIR)/data/bpej_pokenav_manifest.json
BPEJ_EXTRACTED_POKENAV_DIR := $(BUILD_DIR)/extracted_pokenav
BPEJ_POKENAV_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_pokenav_extracted.ok
BPEJ_BERRY_MANIFEST := $(TOOLS_DIR)/data/bpej_berry_manifest.json
BPEJ_EXTRACTED_BERRY_DIR := $(BUILD_DIR)/extracted_berry
BPEJ_BERRY_EXTRACTED_OK := $(BUILD_GENERATED_DIR)/$(ASSET_SOURCE)_berry_extracted.ok
BPEJ_EXTRACTED_MID_NAMES := mus_dummy mus_level_up se_use_item se_pc_login se_pc_off se_pc_on se_select se_win_open se_wall_hit se_door se_exit se_bike_bell se_flee se_not_effective se_effective se_super_effective se_ball_open se_faint se_sliding_door se_ship se_bang se_pin se_boo se_ball se_a se_i se_u se_e se_o se_n se_success se_failure se_bike_hop se_switch se_click se_fu_zaku se_contest_condition_lose se_lavaridge_fall_warp se_ice_stairs se_ice_break se_ice_crack se_fall se_unlock se_warp_in se_warp_out se_rotating_gate se_truck_stop se_truck_unload se_truck_door se_save se_ball_bounce_1 se_ball_bounce_2 se_ball_bounce_3 se_ball_bounce_4 se_ball_trade se_ball_throw se_note_c se_note_d se_note_e se_note_f se_note_g se_note_a se_note_b se_note_c_high se_puddle se_bridge_walk se_itemfinder se_ding_dong se_balloon_red se_balloon_blue se_balloon_yellow se_breakable_door se_mud_ball se_field_poison se_escalator se_thunderstorm_stop se_downpour_stop se_rain_stop se_thunder se_thunder2 se_elevator se_roulette_ball se_roulette_ball2 se_shop se_contest_heart se_contest_curtain_rise se_contest_curtain_fall se_contest_icon_change se_contest_icon_clear se_contest_mons_turn se_shiny se_intro_blast se_mugshot se_vend se_orb se_dex_scroll se_dex_page se_pokenav_on se_pokenav_off se_dex_search se_egg_hatch se_ball_tray_enter se_ball_tray_ball se_ball_tray_exit se_glass_flute se_m_thunderbolt se_m_thunderbolt2 se_m_harden se_m_nightmare se_m_vital_throw se_m_vital_throw2 se_m_bubble se_m_bubble2 se_m_bubble3 se_m_rain_dance se_m_cut se_m_string_shot se_m_rock_throw se_m_gust2 se_m_double_slap se_m_double_team se_m_razor_wind se_m_thunder_wave se_m_comet_punch se_m_mega_kick se_m_mega_kick2 se_m_crabhammer se_m_jump_kick se_m_flame_wheel2 se_m_fire_punch se_m_toxic se_m_sacred_fire se_m_sacred_fire2 se_m_ember se_m_take_down se_m_blizzard2 se_m_scratch se_m_vicegrip se_m_wing_attack se_m_fly se_m_sand_attack se_m_razor_wind2 se_m_bite se_m_headbutt se_m_surf se_m_hydro_pump se_m_whirlpool se_m_horn_attack se_m_tail_whip se_m_mist se_m_poison_powder se_m_bind se_m_dragon_rage se_m_pay_day se_m_dig se_m_dizzy_punch se_m_self_destruct se_m_explosion se_m_absorb_2 se_m_absorb se_m_screech se_m_bubble_beam2 se_m_supersonic se_m_belly_drum se_m_metronome se_m_bonemerang se_m_lick se_m_psybeam se_m_faint_attack se_m_swords_dance se_m_leer se_m_swagger se_m_swagger2 se_m_heal_bell se_m_confuse_ray se_m_snore se_m_brick_break se_m_giga_drain se_m_psybeam2 se_m_solar_beam se_m_petal_dance se_m_teleport se_m_minimize se_m_sketch se_m_swift se_m_detect se_m_lock_on se_m_charm se_m_charge se_m_strength se_m_reversal se_m_acid_armor se_m_tri_attack se_m_tri_attack2 se_m_encore se_m_baton_pass se_m_milk_drink se_m_attract se_m_attract2 se_m_morning_sun se_m_flatter se_m_sand_tomb se_m_grasswhistle se_m_spit_up se_m_dive se_m_twister se_m_sweet_scent se_m_yawn se_m_sky_uppercut se_m_stat_increase se_m_heat_wave se_m_uproar se_m_hail se_m_cosmic_power se_m_teeter_dance se_m_stat_decrease se_m_haze se_pokenav_call se_rg_door se_rg_card_flip se_rg_card_flipping se_rg_card_open se_rg_bag_cursor se_rg_bag_pocket se_rg_ball_click se_rg_shop se_rg_ss_anne_horn se_rg_help_open se_rg_help_close se_rg_help_error se_rg_deoxys_move se_rg_poke_jump_success se_rg_poke_jump_failure se_pokenav_hang_up se_arena_timeup1 se_arena_timeup2 se_pike_curtain_close se_pike_curtain_open mus_heal mus_obtain_badge mus_obtain_item mus_evolved mus_obtain_tmhm mus_evolution_intro mus_move_deleted mus_obtain_berry mus_slots_jackpot mus_slots_win mus_too_bad mus_intro mus_obtain_b_points mus_register_match_call mus_obtain_symbol mus_rg_jigglypuff mus_rg_heal mus_rg_dex_rating mus_rg_obtain_key_item mus_rg_caught_intro mus_rg_photo mus_rg_new_game_exit mus_rg_poke_flute
# Tool executables
SMOLTM       := $(TOOLS_DIR)/compresSmol/compresSmolTilemap$(EXE)
SMOL         := $(TOOLS_DIR)/compresSmol/compresSmol$(EXE)
RLFAST       := $(TOOLS_DIR)/rl_compress/rl_compress$(EXE)
GFX          := $(TOOLS_DIR)/gbagfx/gbagfx$(EXE)
WAV2AGB      := $(TOOLS_DIR)/wav2agb/wav2agb$(EXE)
MID          := $(TOOLS_DIR)/mid2agb/mid2agb$(EXE)
SCANINC      := $(TOOLS_DIR)/scaninc/scaninc$(EXE)
PREPROC      := $(TOOLS_DIR)/preproc/preproc$(EXE)
RAMSCRGEN    := $(TOOLS_DIR)/ramscrgen/ramscrgen$(EXE)
FIX          := $(TOOLS_DIR)/gbafix/gbafix$(EXE)
MAPJSON      := $(TOOLS_DIR)/mapjson/mapjson$(EXE)
JSONPROC     := $(TOOLS_DIR)/jsonproc/jsonproc$(EXE)
TRAINERPROC  := $(TOOLS_DIR)/trainerproc/trainerproc$(EXE)
PATCHELF     := $(TOOLS_DIR)/patchelf/patchelf$(EXE)
ifeq ($(shell uname),Darwin)
    ROMTEST ?= $(shell command -v mgba-rom-test-mac 2>/dev/null || echo $(TOOLS_DIR)/mgba/mgba-rom-test-mac)
    ROMTESTHYDRA := $(shell command -v mgba-rom-test-hydra 2>/dev/null || echo $(TOOLS_DIR)/mgba-rom-test-hydra/mgba-rom-test-hydra)
else ifeq ($(shell uname),Linux)
    ROMTEST ?= $(shell command -v mgba-rom-test 2>/dev/null || echo $(TOOLS_DIR)/mgba/mgba-rom-test)
    ROMTESTHYDRA := $(shell command -v mgba-rom-test-hydra 2>/dev/null || echo $(TOOLS_DIR)/mgba-rom-test-hydra/mgba-rom-test-hydra)
else
    ROMTEST ?= $(TOOLS_DIR)/mgba/mgba-rom-test$(EXE)
    ROMTESTHYDRA := $(TOOLS_DIR)/mgba-rom-test-hydra/mgba-rom-test-hydra$(EXE)
endif

# Learnset helper is a Python script
LEARNSET_HELPERS_DIR := $(TOOLS_DIR)/learnset_helpers
LEARNSET_HELPERS_DATA_DIR := $(LEARNSET_HELPERS_DIR)/porymoves_files
LEARNSET_HELPERS_BUILD_DIR := $(LEARNSET_HELPERS_DIR)/build
ALL_LEARNABLES_JSON := $(DATA_SRC_SUBDIR)/pokemon/all_learnables.json
ALL_TUTORS_JSON := $(LEARNSET_HELPERS_BUILD_DIR)/all_tutors.json
ALL_TEACHING_TYPES_JSON := $(LEARNSET_HELPERS_BUILD_DIR)/all_teaching_types.json

# wild_encounters.h is generated by a Python script
WILD_ENCOUNTERS_TOOL_DIR := $(TOOLS_DIR)/wild_encounters
AUTO_GEN_TARGETS += $(DATA_SRC_SUBDIR)/wild_encounters.h

MISC_TOOL_DIR := $(TOOLS_DIR)/misc
AUTO_GEN_TARGETS +=  $(INCLUDE_DIRS)/constants/script_commands.h
AUTO_GEN_TARGETS += $(BPEJ_VERIFIED_OK)
AUTO_GEN_TARGETS += $(BPEJ_SOUND_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_POKEDEX_MANIFEST)
AUTO_GEN_TARGETS += $(BPEJ_POKEDEX_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_BATTLE_BACKGROUND_MANIFEST)
AUTO_GEN_TARGETS += $(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_CONTEST_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_INTRO_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_POKENAV_EXTRACTED_OK)
AUTO_GEN_TARGETS += $(BPEJ_BERRY_EXTRACTED_OK)

POKEDEX_TEXT_TOOL := $(TOOLS_DIR)/pokedex_kanji.py
POKEDEX_TEXT_MANIFEST := $(TOOLS_DIR)/data/pokedex_kanji_manifest.json
POKEDEX_TEXT_HEADER := $(DATA_SRC_SUBDIR)/pokemon/pokedex_text_selected.h
POKEDEX_TEXT_STAMP := $(BUILD_GENERATED_DIR)/pokedex_text/selected.ok
AUTO_GEN_TARGETS += $(POKEDEX_TEXT_STAMP)

# Kanji used by display strings get a code in charmap_kanji.txt and their
# glyphs are generated before anything is encoded. See docs/kanji.md.
KANJI_TOOL_DIR := $(TOOLS_DIR)/kanji
KANJI_GEN_DIR := $(BUILD_GENERATED_DIR)/kanji
KANJI_STAMP := $(KANJI_GEN_DIR)/kanji.ok
KANJI_BUILD_CHARMAP := $(KANJI_GEN_DIR)/charmap.txt
# make cannot depend on paths with spaces (e.g. "items - コピー.h"); the scan still reads them.
KANJI_SCAN_SRCS := $(shell find src include data test -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' -o -name '*.s' \) ! -name '* *' 2>/dev/null)
AUTO_GEN_TARGETS += $(KANJI_STAMP)

$(DATA_SRC_SUBDIR)/wild_encounters.h: $(DATA_SRC_SUBDIR)/wild_encounters.json $(WILD_ENCOUNTERS_TOOL_DIR)/wild_encounters_to_header.py $(INCLUDE_DIRS)/config/overworld.h $(INCLUDE_DIRS)/config/dexnav.h
	python3 $(WILD_ENCOUNTERS_TOOL_DIR)/wild_encounters_to_header.py

$(INCLUDE_DIRS)/constants/script_commands.h: $(MISC_TOOL_DIR)/make_scr_cmd_constants.py $(DATA_ASM_SUBDIR)/script_cmd_table.inc
	python3  $(MISC_TOOL_DIR)/make_scr_cmd_constants.py

$(BUILD_GENERATED_DIR):
	mkdir -p $@

$(BPEJ_POKEDEX_MANIFEST): $(BPEJ_POKEDEX_SYMBOLS) $(TOOLS_DIR)/generate_bpej_pokedex_manifest.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/generate_bpej_pokedex_manifest.py --symbols $< --output $@

$(BPEJ_BATTLE_BACKGROUND_MANIFEST): $(BPEJ_BATTLE_BACKGROUND_SYMBOLS) $(TOOLS_DIR)/generate_bpej_battle_background_manifest.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/generate_bpej_battle_background_manifest.py --symbols $< --output $@

FORCE_BPEJ_BATTLE_BACKGROUNDS:

FORCE_BPEJ_CONTEST_ASSETS:

FORCE_BPEJ_INTRO_ASSETS:

FORCE_BPEJ_POKENAV_ASSETS:

FORCE_BPEJ_BERRY_ASSETS:

ifeq ($(ASSET_SOURCE),bpej)
$(BPEJ_VERIFIED_OK): baserom.gba $(TOOLS_DIR)/check_baserom_jp.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/check_baserom_jp.py --baserom baserom.gba --output $@

$(BPEJ_SOUND_EXTRACTED_OK): baserom.gba .map_version $(BPEJ_VERIFIED_OK) $(BPEJ_SOUND_MANIFEST) $(TOOLS_DIR)/extract_bpej_sound.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_sound.py --baserom baserom.gba --manifest $(BPEJ_SOUND_MANIFEST) --out $(BPEJ_EXTRACTED_SOUND_DIR) --stamp $@

$(BPEJ_POKEDEX_EXTRACTED_OK): baserom.gba .map_version $(BPEJ_VERIFIED_OK) $(BPEJ_POKEDEX_MANIFEST) $(TOOLS_DIR)/extract_bpej_pokedex.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_pokedex.py --baserom baserom.gba --manifest $(BPEJ_POKEDEX_MANIFEST) --stamp $@

$(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK): FORCE_BPEJ_BATTLE_BACKGROUNDS baserom.gba $(BPEJ_VERIFIED_OK) $(BPEJ_BATTLE_BACKGROUND_MANIFEST) $(BPEJ_BATTLE_BACKGROUND_CUSTOM_INPUTS) $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py --baserom baserom.gba --manifest $(BPEJ_BATTLE_BACKGROUND_MANIFEST) --stamp $@

$(BPEJ_CONTEST_EXTRACTED_OK): FORCE_BPEJ_CONTEST_ASSETS baserom.gba $(BPEJ_VERIFIED_OK) $(BPEJ_CONTEST_MANIFEST) $(TOOLS_DIR)/extract_bpej_contest.py $(TOOLS_DIR)/check_baserom_jp.py $(TOOLS_DIR)/extract_bpej_pokedex.py $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_contest.py --baserom baserom.gba --manifest $(BPEJ_CONTEST_MANIFEST) --stamp $@

$(BPEJ_INTRO_EXTRACTED_OK): FORCE_BPEJ_INTRO_ASSETS baserom.gba $(BPEJ_VERIFIED_OK) $(BPEJ_INTRO_MANIFEST) $(TOOLS_DIR)/extract_bpej_intro.py $(TOOLS_DIR)/extract_bpej_contest.py $(TOOLS_DIR)/check_baserom_jp.py $(TOOLS_DIR)/extract_bpej_pokedex.py $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_intro.py --baserom baserom.gba --manifest $(BPEJ_INTRO_MANIFEST) --stamp $@

$(BPEJ_POKENAV_EXTRACTED_OK): FORCE_BPEJ_POKENAV_ASSETS baserom.gba $(BPEJ_VERIFIED_OK) $(BPEJ_POKENAV_MANIFEST) $(TOOLS_DIR)/extract_bpej_pokenav.py $(TOOLS_DIR)/extract_bpej_contest.py $(TOOLS_DIR)/check_baserom_jp.py $(TOOLS_DIR)/extract_bpej_pokedex.py $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_pokenav.py --baserom baserom.gba --manifest $(BPEJ_POKENAV_MANIFEST) --stamp $@

$(BPEJ_BERRY_EXTRACTED_OK): FORCE_BPEJ_BERRY_ASSETS baserom.gba $(BPEJ_VERIFIED_OK) $(BPEJ_BERRY_MANIFEST) $(TOOLS_DIR)/extract_bpej_berry.py $(TOOLS_DIR)/extract_bpej_contest.py $(TOOLS_DIR)/check_baserom_jp.py $(TOOLS_DIR)/extract_bpej_pokedex.py $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/extract_bpej_berry.py --baserom baserom.gba --manifest $(BPEJ_BERRY_MANIFEST) --stamp $@

else
FRLG_ASSET_TOOL := python3 $(TOOLS_DIR)/extract_frlg_assets.py --baserom "$(BASEROM)" --probes $(FRLG_ASSET_PROBES)
FRLG_ASSET_DEPS := $(BPEJ_VERIFIED_OK) .map_version $(FRLG_ASSET_PROBES) $(TOOLS_DIR)/extract_frlg_assets.py $(TOOLS_DIR)/check_baserom_frlg.py $(TOOLS_DIR)/extract_bpej_contest.py $(TOOLS_DIR)/extract_bpej_sound.py $(TOOLS_DIR)/extract_bpej_pokedex.py $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py

# With neither baserom_fr.gba nor baserom_lg.gba, the check runs (and stops the build with the message)
$(BPEJ_VERIFIED_OK): $(if $(BASEROM),$(BASEROM),FORCE_FRLG_BASEROM) .map_version $(TOOLS_DIR)/check_baserom_frlg.py | $(BUILD_GENERATED_DIR)
	python3 $(TOOLS_DIR)/check_baserom_frlg.py --prefer $(FRLG_EDITION) --output $@

FORCE_FRLG_BASEROM:

$(BPEJ_SOUND_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_SOUND_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind sound --manifest $(BPEJ_SOUND_MANIFEST) --stamp $@

$(BPEJ_POKEDEX_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_POKEDEX_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind pokedex --manifest $(BPEJ_POKEDEX_MANIFEST) --stamp $@

$(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_BATTLE_BACKGROUND_MANIFEST) $(BPEJ_BATTLE_BACKGROUND_CUSTOM_INPUTS) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind battle_backgrounds --manifest $(BPEJ_BATTLE_BACKGROUND_MANIFEST) --stamp $@

$(BPEJ_CONTEST_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_CONTEST_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind contest --manifest $(BPEJ_CONTEST_MANIFEST) --stamp $@

$(BPEJ_INTRO_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_INTRO_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind intro --manifest $(BPEJ_INTRO_MANIFEST) --stamp $@

$(BPEJ_POKENAV_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_POKENAV_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind pokenav --manifest $(BPEJ_POKENAV_MANIFEST) --stamp $@

$(BPEJ_BERRY_EXTRACTED_OK): $(FRLG_ASSET_DEPS) $(BPEJ_BERRY_MANIFEST) | $(BUILD_GENERATED_DIR)
	$(FRLG_ASSET_TOOL) --kind berry --manifest $(BPEJ_BERRY_MANIFEST) --stamp $@

endif

# Refresh make's file timestamps after extraction, including repaired files and
# custom overrides. Unchanged bytes retain their mtime and do not rebuild C.
$(BPEJ_EXTRACTED_CONTEST_DIR)/%: $(BPEJ_CONTEST_EXTRACTED_OK) FORCE_BPEJ_CONTEST_ASSETS
	@test -f "$@" || { echo "error: missing extracted contest asset: $@; $(BASEROM_REQUIRED_MESSAGE)"; exit 1; }

$(BPEJ_EXTRACTED_INTRO_DIR)/%: $(BPEJ_INTRO_EXTRACTED_OK) FORCE_BPEJ_INTRO_ASSETS
	@test -f "$@" || { echo "error: missing extracted opening/title asset: $@; $(BASEROM_REQUIRED_MESSAGE)"; exit 1; }

$(BPEJ_EXTRACTED_POKENAV_DIR)/%: $(BPEJ_POKENAV_EXTRACTED_OK) FORCE_BPEJ_POKENAV_ASSETS
	@test -f "$@" || { echo "error: missing extracted Pokenav asset: $@; $(BASEROM_REQUIRED_MESSAGE)"; exit 1; }

$(BPEJ_EXTRACTED_BERRY_DIR)/%: $(BPEJ_BERRY_EXTRACTED_OK) FORCE_BPEJ_BERRY_ASSETS
	@test -f "$@" || { echo "error: missing extracted berry asset: $@; $(BASEROM_REQUIRED_MESSAGE)"; exit 1; }

PERL := perl
SHA1 := $(shell { command -v sha1sum || command -v shasum; } 2>/dev/null) -c

MAKEFLAGS += --no-print-directory

# Clear the default suffixes
.SUFFIXES:
# Don't delete intermediate files
.SECONDARY:
# Delete files that weren't built properly
.DELETE_ON_ERROR:

RULES_NO_SCAN += libagbsyscall clean clean-assets tidy tidymodern tidycheck tidyrelease generated clean-generated clean-teachables clean-teachables_intermediates check-bpej-pokedex-outputs check-bpej-battle-background-outputs FORCE_BPEJ_BATTLE_BACKGROUNDS
RULES_NO_SCAN += extract-bpej-contest check-bpej-contest-outputs clean-bpej-contest-assets FORCE_BPEJ_CONTEST_ASSETS
RULES_NO_SCAN += extract-bpej-intro check-bpej-intro-outputs clean-bpej-intro-assets FORCE_BPEJ_INTRO_ASSETS
RULES_NO_SCAN += extract-bpej-pokenav check-bpej-pokenav-outputs clean-bpej-pokenav-assets FORCE_BPEJ_POKENAV_ASSETS
RULES_NO_SCAN += extract-bpej-berry check-bpej-berry-outputs clean-bpej-berry-assets FORCE_BPEJ_BERRY_ASSETS
RULES_NO_SCAN += FORCE_FRLG_BASEROM
.PHONY: all rom agbcc modern compare check debug release
.PHONY: $(RULES_NO_SCAN)

infoshell = $(foreach line, $(shell $1 | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))

# Check if we need to scan dependencies based on the chosen rule OR user preference
NODEP ?= 0
# Check if we need to pre-build tools and generate assets based on the chosen rule.
SETUP_PREREQS ?= 1
# Disable dependency scanning for rules that don't need it.
ifneq (,$(MAKECMDGOALS))
  ifeq (,$(filter-out $(RULES_NO_SCAN),$(MAKECMDGOALS)))
    NODEP := 1
    SETUP_PREREQS := 0
  endif
endif

.SHELLSTATUS ?= 0

ifeq ($(SETUP_PREREQS),1)
  # If set on: Default target or a rule requiring a scan
  # Forcibly execute `make tools` since we need them for what we are doing.
  $(foreach line, $(shell $(MAKE) -f make_tools.mk | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))
  ifneq ($(.SHELLSTATUS),0)
    $(error Errors occurred while building tools. See error messages above for more details)
  endif
  # Oh and also generate mapjson sources before we use `SCANINC`.
  $(foreach line, $(shell $(MAKE) MAP_VERSION=$(MAP_VERSION) FRLG_EDITION=$(FRLG_EDITION) generated | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))
  ifneq ($(.SHELLSTATUS),0)
    $(error Errors occurred while generating map-related sources. See error messages above for more details)
  endif
endif

# Collect sources
C_SRCS_IN := $(wildcard $(C_SUBDIR)/*.c $(C_SUBDIR)/*/*.c $(C_SUBDIR)/*/*/*.c)
C_SRCS := $(foreach src,$(C_SRCS_IN),$(if $(findstring .inc.c,$(src)),,$(src)))
C_OBJS := $(patsubst $(C_SUBDIR)/%.c,$(C_BUILDDIR)/%.o,$(C_SRCS))

TEST_SRCS_IN := $(wildcard $(TEST_SUBDIR)/*.c $(TEST_SUBDIR)/*/*.c $(TEST_SUBDIR)/*/*/*.c)
TEST_SRCS := $(foreach src,$(TEST_SRCS_IN),$(if $(findstring .inc.c,$(src)),,$(src)))
TEST_OBJS := $(patsubst $(TEST_SUBDIR)/%.c,$(TEST_BUILDDIR)/%.o,$(TEST_SRCS))
TEST_OBJS_REL := $(patsubst $(OBJ_DIR)/%,%,$(TEST_OBJS))

C_ASM_SRCS := $(wildcard $(C_SUBDIR)/*.s $(C_SUBDIR)/*/*.s $(C_SUBDIR)/*/*/*.s)
C_ASM_OBJS := $(patsubst $(C_SUBDIR)/%.s,$(C_BUILDDIR)/%.o,$(C_ASM_SRCS))

ASM_SRCS := $(wildcard $(ASM_SUBDIR)/*.s)
ASM_OBJS := $(patsubst $(ASM_SUBDIR)/%.s,$(ASM_BUILDDIR)/%.o,$(ASM_SRCS))

DATA_ASM_SRCS := $(wildcard $(DATA_ASM_SUBDIR)/*.s)
DATA_ASM_OBJS := $(patsubst $(DATA_ASM_SUBDIR)/%.s,$(DATA_ASM_BUILDDIR)/%.o,$(DATA_ASM_SRCS))

MID_SRCS := $(wildcard $(MID_SUBDIR)/*.mid)
ifneq ($(strip $(BPEJ_EXTRACTED_MID_NAMES)),)
MID_SRCS := $(filter-out $(addprefix $(MID_SUBDIR)/,$(addsuffix .mid,$(BPEJ_EXTRACTED_MID_NAMES))),$(MID_SRCS))
endif
MID_OBJS := $(patsubst $(MID_SUBDIR)/%.mid,$(MID_BUILDDIR)/%.o,$(MID_SRCS))
ifneq ($(strip $(BPEJ_EXTRACTED_MID_NAMES)),)
BPEJ_EXTRACTED_MID_OBJS := $(addprefix $(MID_BUILDDIR)/,$(addsuffix .o,$(BPEJ_EXTRACTED_MID_NAMES)))
MID_OBJS += $(BPEJ_EXTRACTED_MID_OBJS)
endif

OBJS     := $(C_OBJS) $(C_ASM_OBJS) $(ASM_OBJS) $(DATA_ASM_OBJS) $(MID_OBJS)
OBJS_REL := $(patsubst $(OBJ_DIR)/%,%,$(OBJS))

SUBDIRS  := $(sort $(dir $(OBJS) $(dir $(TEST_OBJS))))
$(shell mkdir -p $(SUBDIRS))

# Pretend rules that are actually flags defer to `make all`
modern: all
compare: all
debug: all
release: all
# Uncomment the next line, and then comment the 4 lines after it to reenable agbcc.
#agbcc: all
agbcc:
	@echo "'make agbcc' is deprecated as of pokeemerald-expansion 1.9 and will be removed in 1.10."
	@echo "Search for 'agbcc: all' in Makefile to reenable agbcc."
	@exit 1

LD_SCRIPT_TEST := ld_script_test.ld

$(OBJ_DIR)/ld_script_test.ld: $(LD_SCRIPT_TEST)
	cd $(OBJ_DIR) && sed "s#tools/#../../tools/#g" ../../$(LD_SCRIPT_TEST) > ld_script_test.ld

$(TESTELF): $(OBJ_DIR)/ld_script_test.ld $(OBJS) $(TEST_OBJS) libagbsyscall tools check-tools
	@echo "cd $(OBJ_DIR) && $(LD) -T ld_script_test.ld -o ../../$@ <objects> <test-objects> <lib>"
	@cd $(OBJ_DIR) && $(LD) $(TESTLDFLAGS) -T ld_script_test.ld -o ../../$@ $(OBJS_REL) $(TEST_OBJS_REL) $(LIB)
	$(FIX) $@ -t"$(TITLE)" -c$(GAME_CODE) -m$(MAKER_CODE) -r$(REVISION) -d0 --silent
	$(PATCHELF) $(TESTELF) gTestRunnerArgv "$(TESTS:%*=%)\0"

ifeq ($(GITHUB_REPOSITORY_OWNER),rh-hideout)
TEST_SKIP_IS_FAIL := \x01
else
TEST_SKIP_IS_FAIL := \x00
endif

check: $(TESTELF)
	@cp $< $(HEADLESSELF)
	$(PATCHELF) $(HEADLESSELF) gTestRunnerHeadless '\x01' gTestRunnerSkipIsFail "$(TEST_SKIP_IS_FAIL)"
	$(ROMTESTHYDRA) $(ROMTEST) $(OBJCOPY) $(HEADLESSELF)

# Other rules
rom: $(ROM)
ifeq ($(COMPARE),1)
	@$(SHA1) rom.sha1
endif

syms: $(SYM)

clean: tidy clean-tools clean-check-tools clean-generated clean-assets
	@$(MAKE) clean -C libagbsyscall

clean-assets:
	rm -rf $(ASSETS_DIR_NAME)
	rm -f $(MID_SUBDIR)/*.s
	rm -f $(DATA_ASM_SUBDIR)/layouts/layouts.inc $(DATA_ASM_SUBDIR)/layouts/layouts_table.inc
	rm -f $(DATA_ASM_SUBDIR)/maps/connections.inc $(DATA_ASM_SUBDIR)/maps/events.inc $(DATA_ASM_SUBDIR)/maps/groups.inc $(DATA_ASM_SUBDIR)/maps/headers.inc $(DATA_SRC_SUBDIR)/map_group_count.h
	rm -f .map_version
	find sound -iname '*.bin' -exec rm {} +
	find . -path './graphics/custom' -prune -o -type f \( -iname '*.1bpp' -o -iname '*.4bpp' -o -iname '*.8bpp' -o -iname '*.gbapal' -o -iname '*.lz' -o -iname '*.smol' -o -iname '*.fastSmol' -o -iname '*.smolTM' -o -iname '*.rlfast' -o -iname '*.rl' -o -iname '*.latfont' -o -iname '*.hwjpnfont' -o -iname '*.fwjpnfont' \) -exec rm {} +
	find $(DATA_ASM_SUBDIR)/maps \( -iname 'connections.inc' -o -iname 'events.inc' -o -iname 'header.inc' \) -exec rm {} +

tidy: tidymodern tidycheck tidydebug tidyrelease

tidymodern:
	rm -f poke*.gba poke*.elf poke*.map
	rm -rf $(OBJ_DIR_NAME)

tidycheck:
	rm -f $(TESTELF) $(HEADLESSELF)
	rm -rf $(OBJ_DIR_NAME_TEST)

tidydebug:
	rm -rf $(OBJ_DIR_NAME_DEBUG)

tidyrelease:
ifeq ($(RELEASE),1)
	rm -f $(ROM_NAME) $(ELF_NAME) $(MAP_NAME)
else # Manually remove the release files on clean/tidy
	rm -f $(FILE_NAME)-release.gba $(FILE_NAME)-release.elf $(FILE_NAME)-release.map
endif
	rm -rf $(OBJ_DIR_NAME_RELEASE)

# Other rules
include graphics_file_rules.mk
include map_data_rules.mk
include spritesheet_rules.mk
include json_data_rules.mk
include audio_rules.mk
include trainer_rules.mk

# Other generated sources (trainers.h, region map names...) contain text too,
# so the kanji scan runs after them.
.PHONY: FORCE_POKEDEX_TEXT
FORCE_POKEDEX_TEXT:

# Select text before the font scan. Kana mode does not read corpus downloads.
# It preprocesses include/global.h, which needs generated headers such as map_groups.h.
$(POKEDEX_TEXT_STAMP): $(filter-out $(POKEDEX_TEXT_STAMP) $(KANJI_STAMP),$(AUTO_GEN_TARGETS))
$(POKEDEX_TEXT_STAMP): FORCE_POKEDEX_TEXT $(POKEDEX_TEXT_TOOL) $(POKEDEX_TEXT_MANIFEST) $(wildcard include/config/*.h) $(wildcard graphics/fonts/kanji/koden12_atlas.*) charmap.txt charmap_kanji.txt
	python3 $(POKEDEX_TEXT_TOOL) generate --cpp "$(CPP) $(CPPFLAGS) -P -x c -" --stamp $@

.PHONY: FORCE_KANJI_SCAN
FORCE_KANJI_SCAN:

# A rescan also detects deleted sources and repairs missing generated files.
# The tool preserves glyph/table mtimes when their contents are unchanged.
$(KANJI_STAMP): FORCE_KANJI_SCAN $(filter-out $(KANJI_STAMP),$(AUTO_GEN_TARGETS)) $(KANJI_SCAN_SRCS) charmap.txt charmap_kanji.txt $(wildcard $(KANJI_TOOL_DIR)/*.py) $(wildcard graphics/fonts/kanji/koden12_atlas.*)
	python3 $(KANJI_TOOL_DIR)/kanji_gen.py update --stamp $@

$(C_OBJS) $(C_ASM_OBJS) $(DATA_ASM_OBJS) $(MID_OBJS) $(TEST_OBJS): charmap.txt charmap_kanji.txt $(KANJI_BUILD_CHARMAP)

# NOTE: Tools must have been built prior (FIXME)
# so you can't really call this rule directly
generated: $(AUTO_GEN_TARGETS)
	@: # Silence the "Nothing to be done for `generated'" message, which some people were confusing for an error.

check-bpej-pokedex-outputs: $(BPEJ_POKEDEX_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_pokedex.py --manifest $(BPEJ_POKEDEX_MANIFEST) --stamp $(BPEJ_POKEDEX_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind pokedex --manifest $(BPEJ_POKEDEX_MANIFEST) --stamp $(BPEJ_POKEDEX_EXTRACTED_OK) --check
endif

check-bpej-battle-background-outputs: $(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_battle_backgrounds.py --manifest $(BPEJ_BATTLE_BACKGROUND_MANIFEST) --stamp $(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind battle_backgrounds --manifest $(BPEJ_BATTLE_BACKGROUND_MANIFEST) --stamp $(BPEJ_BATTLE_BACKGROUND_EXTRACTED_OK) --check
endif

extract-bpej-contest: $(BPEJ_CONTEST_EXTRACTED_OK)

check-bpej-contest-outputs: $(BPEJ_CONTEST_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_contest.py --manifest $(BPEJ_CONTEST_MANIFEST) --stamp $(BPEJ_CONTEST_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind contest --manifest $(BPEJ_CONTEST_MANIFEST) --stamp $(BPEJ_CONTEST_EXTRACTED_OK) --check
endif

clean-bpej-contest-assets:
	rm -rf $(BPEJ_EXTRACTED_CONTEST_DIR)
	rm -f $(BPEJ_CONTEST_EXTRACTED_OK)

extract-bpej-intro: $(BPEJ_INTRO_EXTRACTED_OK)

check-bpej-intro-outputs: $(BPEJ_INTRO_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_intro.py --manifest $(BPEJ_INTRO_MANIFEST) --stamp $(BPEJ_INTRO_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind intro --manifest $(BPEJ_INTRO_MANIFEST) --stamp $(BPEJ_INTRO_EXTRACTED_OK) --check
endif

clean-bpej-intro-assets:
	rm -rf $(BPEJ_EXTRACTED_INTRO_DIR)
	rm -f $(BPEJ_INTRO_EXTRACTED_OK)

extract-bpej-pokenav: $(BPEJ_POKENAV_EXTRACTED_OK)

check-bpej-pokenav-outputs: $(BPEJ_POKENAV_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_pokenav.py --manifest $(BPEJ_POKENAV_MANIFEST) --stamp $(BPEJ_POKENAV_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind pokenav --manifest $(BPEJ_POKENAV_MANIFEST) --stamp $(BPEJ_POKENAV_EXTRACTED_OK) --check
endif

clean-bpej-pokenav-assets:
	rm -rf $(BPEJ_EXTRACTED_POKENAV_DIR)
	rm -f $(BPEJ_POKENAV_EXTRACTED_OK)

extract-bpej-berry: $(BPEJ_BERRY_EXTRACTED_OK)

check-bpej-berry-outputs: $(BPEJ_BERRY_EXTRACTED_OK)
ifeq ($(ASSET_SOURCE),bpej)
	python3 $(TOOLS_DIR)/extract_bpej_berry.py --manifest $(BPEJ_BERRY_MANIFEST) --stamp $(BPEJ_BERRY_EXTRACTED_OK) --check
else
	$(FRLG_ASSET_TOOL) --kind berry --manifest $(BPEJ_BERRY_MANIFEST) --stamp $(BPEJ_BERRY_EXTRACTED_OK) --check
endif

clean-bpej-berry-assets:
	rm -rf $(BPEJ_EXTRACTED_BERRY_DIR)
	rm -f $(BPEJ_BERRY_EXTRACTED_OK)

$(C_BUILDDIR)/graphics.o $(C_BUILDDIR)/berry_tag_screen.o $(C_BUILDDIR)/berry_blender.o $(C_BUILDDIR)/berry_crush.o $(C_BUILDDIR)/event_object_movement.o: | check-bpej-berry-outputs


%.s:   ;
%.png: ;
%.pal: ;
%.wav: ;

%.1bpp:     %.png  ; $(GFX) $< $@
%.4bpp:     %.png  ; $(GFX) $< $@
%.8bpp:     %.png  ; $(GFX) $< $@
%.gbapal:   %.pal  ; $(GFX) $< $@
%.gbapal:   %.png  ; $(GFX) $< $@
%.lz:       %      ; $(GFX) $< $@
%.smolTM:   %      ; $(SMOLTM) $< $@
%.fastSmol: %      ; $(SMOL) -w $< $@ false false false
%.smol:     %      ; $(SMOL) -w $< $@
%.rlfast:   %      ; $(RLFAST) $< $@
%.rl:       %      ; $(GFX) $< $@

clean-teachables_intermediates:
	@python3 $(LEARNSET_HELPERS_DIR)/clean_teachable_intermediates.py

clean-generated: clean-teachables_intermediates clean-bpej-contest-assets clean-bpej-intro-assets
clean-generated: clean-bpej-pokenav-assets
clean-generated: clean-bpej-berry-assets
	@rm -f $(POKEDEX_TEXT_HEADER)
	@rm -f $(AUTO_GEN_TARGETS)
	@echo "rm -f <AUTO_GEN_TARGETS>"
	@rm -rf $(BUILD_GENERATED_DIR)
	@echo "rm -rf <BUILD_GENERATED_DIR>"
	@rm -rf $(BPEJ_EXTRACTED_SOUND_DIR)
	@echo "rm -rf <BPEJ_EXTRACTED_SOUND_DIR>"
	@rm -rf $(BPEJ_EXTRACTED_POKEDEX_DIR)
	@echo "rm -rf <BPEJ_EXTRACTED_POKEDEX_DIR>"
	@rm -rf $(BPEJ_EXTRACTED_BATTLE_BACKGROUND_DIR)
	@echo "rm -rf <BPEJ_EXTRACTED_BATTLE_BACKGROUND_DIR>"

clean-teachables: clean-teachables_intermediates
	rm -f $(ALL_LEARNABLES_JSON)
	@touch $(C_SUBDIR)/pokemon.c

$(C_BUILDDIR)/librfu_intr.o: CFLAGS := -mthumb-interwork -O2 -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -fno-toplevel-reorder -Wno-pointer-to-int-cast
$(C_BUILDDIR)/berry_crush.o: override CFLAGS += -Wno-address-of-packed-member
$(C_BUILDDIR)/agb_flash.o: override CFLAGS += -fno-toplevel-reorder
$(C_BUILDDIR)/pokedex.o: | check-bpej-pokedex-outputs
$(C_BUILDDIR)/graphics.o: | check-bpej-battle-background-outputs
$(addprefix $(C_BUILDDIR)/,graphics.o contest.o contest_util.o menu_specialized.o pokenav_conditions_gfx.o pokenav_conditions_search_results.o use_pokeblock.o): | check-bpej-contest-outputs
$(addprefix $(C_BUILDDIR)/,graphics.o title_screen.o intro.o intro_credits_graphics.o): | check-bpej-intro-outputs
$(addprefix $(C_BUILDDIR)/,graphics.o pokenav_list.o pokenav_main_menu.o pokenav_match_call_gfx.o pokenav_menu_handler_gfx.o pokenav_region_map.o pokenav_ribbons_list.o pokenav_ribbons_summary.o region_map.o match_call.o): | check-bpej-pokenav-outputs
$(C_BUILDDIR)/pokedex_plus_hgss.o: CFLAGS := -mthumb -mthumb-interwork -O2 -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -Wno-pointer-to-int-cast -Wimplicit-fallthrough -std=gnu17 -Werror -Wall -Wno-strict-aliasing -Wno-attribute-alias -Woverride-init
# Annoyingly we can't turn this on just for src/data/trainers.h
$(C_BUILDDIR)/data.o: CFLAGS += -fno-show-column -fno-diagnostics-show-caret

# Needed for parity with pret
$(C_BUILDDIR)/graphics.o: override CFLAGS += -Wno-missing-braces

# Dependency rules (for the *.c & *.s sources to .o files)
# Have to be explicit or else missing files won't be reported.
$(C_BUILDDIR)/move_relearner.o: $(C_SUBDIR)/move_relearner.c $(DATA_SRC_SUBDIR)/tutor_moves.h
$(C_BUILDDIR)/pokemon.o: $(C_SUBDIR)/pokemon.c $(DATA_SRC_SUBDIR)/pokemon/teachable_learnsets.h
$(C_BUILDDIR)/mining_minigame.o: $(C_BUILDDIR)/mining_minigame.d $(DATA_SRC_SUBDIR)/mining_minigame/enums.h $(DATA_SRC_SUBDIR)/mining_minigame/tile_data.h
$(C_BUILDDIR)/mining_minigame.d: $(C_SUBDIR)/mining_minigame.c $(DATA_SRC_SUBDIR)/mining_minigame/objects.h


# As a side effect, they're evaluated immediately instead of when the rule is invoked.
# It doesn't look like $(shell) can be deferred so there might not be a better way (Icedude_907: there is soon).

$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.c
ifneq ($(KEEP_TEMPS),1)
	@echo "$(CC1) <flags> -o $@ $<"
	@$(CPP) $(CPPFLAGS) $< | $(PREPROC) -i -g $(ASSETS_DIR_NAME) $< $(KANJI_BUILD_CHARMAP) | $(CC1) $(CFLAGS) -o - - | cat - <(echo -e ".text\n\t.align\t2, 0") | $(AS) $(ASFLAGS) -o $@ -
else
	@$(CPP) $(CPPFLAGS) $< -o $(C_BUILDDIR)/$*.i
	@$(PREPROC) -g $(ASSETS_DIR_NAME) $(C_BUILDDIR)/$*.i $(KANJI_BUILD_CHARMAP) | $(CC1) $(CFLAGS) -o $(C_BUILDDIR)/$*.s
	@echo -e ".text\n\t.align\t2, 0\n" >> $(C_BUILDDIR)/$*.s
	$(AS) $(ASFLAGS) -o $@ $(C_BUILDDIR)/$*.s
endif

$(C_BUILDDIR)/%.d: $(C_SUBDIR)/%.c
	$(SCANINC) -M $@ -g $(ASSETS_DIR_NAME) $(INCLUDE_SCANINC_ARGS) -I tools/agbcc/include $<

ifneq ($(NODEP),1)
-include $(ALL_TUTORS_JSON), $(ALL_TEACHING_TYPES_JSON),
-include $(addprefix $(OBJ_DIR)/,$(C_SRCS:.c=.d))
endif

ifeq ($(TEST),1)
$(TEST_BUILDDIR)/%.o: $(TEST_SUBDIR)/%.c
	@echo "$(CC1) <flags> -o $@ $<"
	@$(CPP) $(CPPFLAGS) $< | $(PREPROC) -i -g $(ASSETS_DIR_NAME) $< $(KANJI_BUILD_CHARMAP) | $(CC1) $(CFLAGS) -o - - | cat - <(echo -e ".text\n\t.align\t2, 0") | $(AS) $(ASFLAGS) -o $@ -

$(TEST_BUILDDIR)/%.d: $(TEST_SUBDIR)/%.c
	$(SCANINC) -M $@ -g $(ASSETS_DIR_NAME) $(INCLUDE_SCANINC_ARGS) -I tools/agbcc/include $<

ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(TEST_SRCS:.c=.d))
endif
endif

$(ASM_BUILDDIR)/%.o: $(ASM_SUBDIR)/%.s
	$(AS) $(ASFLAGS) -o $@ $<

$(MID_BUILDDIR)/%.o: $(BPEJ_EXTRACTED_SOUND_DIR)/$(MID_SUBDIR)/%.s $(BPEJ_SOUND_EXTRACTED_OK)
	$(PREPROC) -s $< $(KANJI_BUILD_CHARMAP) | $(CPP) $(CPPFLAGS) $(INCLUDE_SCANINC_ARGS) - | $(PREPROC) -ie $< $(KANJI_BUILD_CHARMAP) | $(AS) $(ASFLAGS) -o $@

$(ASM_BUILDDIR)/%.d: $(ASM_SUBDIR)/%.s
	$(SCANINC) -M $@ -g $(ASSETS_DIR_NAME) $(INCLUDE_SCANINC_ARGS) -I "" $<

ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(ASM_SRCS:.s=.d))
endif

$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.s
	$(PREPROC) $< $(KANJI_BUILD_CHARMAP) | $(CPP) $(CPPFLAGS) $(INCLUDE_SCANINC_ARGS) - | $(PREPROC) -ie $< $(KANJI_BUILD_CHARMAP) | $(AS) $(ASFLAGS) -o $@

$(C_BUILDDIR)/%.d: $(C_SUBDIR)/%.s
	$(SCANINC) -M $@ -g $(ASSETS_DIR_NAME) $(INCLUDE_SCANINC_ARGS) -I "" $<

ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(C_ASM_SRCS:.s=.d))
endif

$(DATA_ASM_BUILDDIR)/%.o: $(DATA_ASM_SUBDIR)/%.s
	$(PREPROC) -s $< $(KANJI_BUILD_CHARMAP) | $(CPP) $(CPPFLAGS) $(INCLUDE_SCANINC_ARGS) - | $(PREPROC) -ie $< $(KANJI_BUILD_CHARMAP) | $(AS) $(ASFLAGS) -o $@

$(DATA_ASM_BUILDDIR)/%.d: $(DATA_ASM_SUBDIR)/%.s
	$(SCANINC) -M $@ -g $(ASSETS_DIR_NAME) $(INCLUDE_SCANINC_ARGS) -I "" $<

ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(DATA_ASM_SRCS:.s=.d))
endif

$(OBJ_DIR)/sym_bss.ld: sym_bss.txt
	$(RAMSCRGEN) .bss $< ENGLISH > $@

$(OBJ_DIR)/sym_common.ld: sym_common.txt $(C_OBJS) $(wildcard common_syms/*.txt)
	$(RAMSCRGEN) COMMON $< ENGLISH -c $(C_BUILDDIR),common_syms > $@

$(OBJ_DIR)/sym_ewram.ld: sym_ewram.txt
	$(RAMSCRGEN) ewram_data $< ENGLISH > $@

MINING_PNGS := $(shell find graphics/mining_minigame/items/ -type f -name '*.png') \
               $(shell find graphics/mining_minigame/stones/ -type f -name '*.png')

MINING_4BPPS := $(MINING_PNGS:%.png=%.4bpp)

MINING_DEPS := $(MINING_4BPPS) $(DATA_SRC_SUBDIR)/mining_minigame/object_tables.json $(TOOLS_DIR)/mining_minigame/analyze_sprites.py

TEACHABLE_DEPS := $(ALL_LEARNABLES_JSON) $(INCLUDE_DIRS)/constants/tms_hms.h $(INCLUDE_DIRS)/config/pokemon.h $(DATA_SRC_SUBDIR)/pokemon/special_movesets.json $(INCLUDE_DIRS)/config/pokedex_plus_hgss.h $(LEARNSET_HELPERS_DIR)/make_teachables.py

$(LEARNSET_HELPERS_BUILD_DIR):
	@mkdir -p $@

$(ALL_LEARNABLES_JSON):
	python3 $(LEARNSET_HELPERS_DIR)/make_learnables.py $(LEARNSET_HELPERS_DATA_DIR) $@

$(ALL_TUTORS_JSON): $(shell find data/ -type f -name '*.inc')  $(LEARNSET_HELPERS_DIR)/make_tutors.py | $(LEARNSET_HELPERS_BUILD_DIR)
	python3 $(LEARNSET_HELPERS_DIR)/make_tutors.py $@

$(ALL_TEACHING_TYPES_JSON): $(wildcard $(DATA_SRC_SUBDIR)/pokemon/species_info/*_families.h)  $(LEARNSET_HELPERS_DIR)/make_teaching_types.py | $(LEARNSET_HELPERS_BUILD_DIR)
	python3 $(LEARNSET_HELPERS_DIR)/make_teaching_types.py $@

$(DATA_SRC_SUBDIR)/pokemon/teachable_learnsets.h: $(TEACHABLE_DEPS) | $(ALL_TUTORS_JSON) $(ALL_TEACHING_TYPES_JSON)
	python3 $(LEARNSET_HELPERS_DIR)/make_teachables.py $(LEARNSET_HELPERS_BUILD_DIR)

$(DATA_SRC_SUBDIR)/tutor_moves.h: $(DATA_SRC_SUBDIR)/pokemon/special_movesets.json | $(ALL_TUTORS_JSON)
	python3 $(LEARNSET_HELPERS_DIR)/make_teachables.py  --tutors $(LEARNSET_HELPERS_BUILD_DIR)

$(DATA_SRC_SUBDIR)/mining_minigame/tile_data.h: $(MINING_DEPS)
	python3 $(TOOLS_DIR)/mining_minigame/analyze_sprites.py

$(DATA_SRC_SUBDIR)/mining_minigame/enums.h: $(DATA_SRC_SUBDIR)/mining_minigame/object_tables.json tools/mining_minigame/mining_enums.json.txt
	$(JSONPROC) $^ $@

$(DATA_SRC_SUBDIR)/mining_minigame/objects.h: $(DATA_SRC_SUBDIR)/mining_minigame/object_tables.json tools/mining_minigame/mining_objects.json.txt
	$(JSONPROC) $^ $@

AUTO_GEN_TARGETS += $(DATA_SRC_SUBDIR)/mining_minigame/tile_data.h $(DATA_SRC_SUBDIR)/mining_minigame/enums.h $(DATA_SRC_SUBDIR)/mining_minigame/objects.h

# Linker script
LD_SCRIPT := ld_script_modern.ld

# Final rules
libagbsyscall:
	@$(MAKE) -C libagbsyscall TOOLCHAIN=$(TOOLCHAIN) MODERN=1

# Enable LTO LDFLAGS if set
ifneq ($(LTO),0)
LDFLAGS := -march=armv4t -mabi=apcs-gnu -mcpu=arm7tdmi -Xlinker -Map=../../$(MAP) -Xlinker --print-memory-usage -Xassembler -meabi=5 -Xassembler -march=armv4t -Xassembler -mcpu=arm7tdmi -Xlinker --gc-sections
LDFLAGS += -Xlinker -flto=auto
$(ELF): $(LD_SCRIPT) $(OBJS) libagbsyscall
	@echo "cd $(OBJ_DIR) && $(ARMCC) $(LDFLAGS) -T ../../$< -o ../../$@ <objs> <libs>"
	+@cd $(OBJ_DIR) && $(ARMCC) $(LDFLAGS) -T ../../$< -o ../../$@ $(OBJS_REL) $(LIB)
	$(FIX) $@ -t"$(TITLE)" -c$(GAME_CODE) -m$(MAKER_CODE) -r$(REVISION) --silent
else
# Output .map file, memory usage readout and gc sections to clean-up unused data
LDFLAGS = -Map ../../$(MAP) --print-memory-usage --gc-sections
$(ELF): $(LD_SCRIPT) $(OBJS) libagbsyscall
	@cd $(OBJ_DIR) && $(LD) $(LDFLAGS) -T ../../$<  -o ../../$@ $(OBJS_REL) $(LIB) | cat
	@echo "cd $(OBJ_DIR) && $(LD) $(LDFLAGS) -T ../../$< -o ../../$@ <objs> <libs> | cat"
	$(FIX) $@ -t"$(TITLE)" -c$(GAME_CODE) -m$(MAKER_CODE) -r$(REVISION) --silent
endif

# Builds the rom from the elf file
$(ROM): $(ELF)
	$(OBJCOPY) -O binary $< $@
	$(FIX) $@ -p --silent

emerald: all
firered: all
leafgreen: all
# Symbol file (`make syms`)
$(SYM): $(ELF)
	$(OBJDUMP) -t $< | sort -u | grep -E "^0[2389]" | $(PERL) -p -e 's/^(\w{8}) (\w).{6} \S+\t(\w{8}) (\S+)$$/\1 \2 \3 \4/g' > $@
