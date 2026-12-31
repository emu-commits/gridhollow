# Gridhollow web build (Emscripten). Runs in GitHub Actions; see .github/workflows/pages.yml.
#   make            -> dist/index.html, index.js, index.wasm, index.data
#   make test       -> headless checks of the web build in Node
#   make check      -> native checks: rules, levels, saves (gcc, runs in seconds)

CC      = emcc
RESX   ?= 320
RESY   ?= 200
FREEDOOM ?= build/freedoom1.wad
WAD     = build/gridhollow.wad
OBJDIR  = build/obj
OUTDIR  = dist

ENGINE_SRC = dummy am_map doomdef doomstat dstrings d_event d_items d_iwad d_loop d_main d_mode d_net \
  f_finale f_wipe g_game hu_lib hu_stuff info i_cdmus i_endoom i_joystick i_scale i_sound i_system i_timer \
  memio m_argv m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc m_random p_ceilng p_doors p_enemy \
  p_floor p_inter p_lights p_map p_maputl p_mobj p_plats p_pspr p_saveg p_setup p_sight p_spec p_switch \
  p_telept p_tick p_user r_bsp r_data r_draw r_main r_plane r_segs r_sky r_things sha1 sounds statdump \
  st_lib st_stuff s_sound tables v_video wi_stuff w_checksum w_file w_main w_wad z_zone w_file_stdc \
  i_input i_video doomgeneric

GAME_SRC = gh_turn gh_live gh_look gh_monster gh_keeper gh_boss gh_ahead gh_dawn gh_fall gh_rpg gh_level gh_gen gh_land gh_outdoor gh_cave gh_vault gh_moon gh_sky gh_ship gh_place gh_relic gh_arms gh_scene gh_title gh_ui gh_save
GAME_HDR = $(wildcard game/*.h) game/gh_assets.def game/gh_things.def

OBJS = $(addprefix $(OBJDIR)/engine/,$(addsuffix .o,$(ENGINE_SRC))) $(OBJDIR)/platform/gh_web.o $(OBJDIR)/platform/gh_sound.o \
  $(addprefix $(OBJDIR)/game/,$(addsuffix .o,$(GAME_SRC)))

CFLAGS  += -O2 -Iengine -Igame -Iplatform/web/include -DFEATURE_SOUND -DDOOMGENERIC_RESX=$(RESX) -DDOOMGENERIC_RESY=$(RESY) \
	       -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types \
	       -Wno-unused-value -Wno-pointer-sign -Wno-parentheses -Wno-dangling-else
LDFLAGS += -O2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=32MB -sEXIT_RUNTIME=0 \
	       -sEXPORTED_FUNCTIONS=_main,_gh_key,_gh_state,_gh_select_weapon,_gh_test,_gh_tap,_gh_look,_gh_stick,_gh_shoot,_gh_next_weapon -sENVIRONMENT=web \
	       --shell-file web/shell.html --preload-file $(WAD)@gridhollow.wad

all: $(OUTDIR)/index.html

$(OUTDIR)/index.html: $(OBJS) web/shell.html web/sw.js web/manifest.webmanifest web/icon.png game/gh_name.h tools/finish_web.py $(WAD)
	@mkdir -p $(OUTDIR)
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	python3 tools/finish_web.py $(OUTDIR)

$(FREEDOOM):
	tools/fetch-freedoom.sh build

$(WAD): $(FREEDOOM) tools/build_wad.py game/gh_assets.def $(wildcard art/*/*.png art/*/sounds/*.wav)
	python3 tools/build_wad.py $(FREEDOOM) $@

$(OBJDIR)/engine/%.o: engine/%.c $(GAME_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/platform/%.o: platform/web/%.c $(GAME_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/game/%.o: game/%.c $(GAME_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build/obj $(OUTDIR)

.PHONY: all clean

# Headless smoke test in Node (no browser needed). Writes build/test/smoke.png.
TESTDIR = build/test
NODE   ?= node
$(TESTDIR)/index.js: $(OBJS) $(WAD)
	@mkdir -p $(TESTDIR)
	$(CC) $(OBJS) -O2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=32MB -sEXIT_RUNTIME=0 \
	  -sEXPORTED_FUNCTIONS=_main,_gh_key,_gh_state,_gh_select_weapon,_gh_test,_gh_tap,_gh_look,_gh_stick,_gh_shoot,_gh_next_weapon -sENVIRONMENT=node -sMODULARIZE=1 --preload-file $(WAD)@gridhollow.wad -o $@

test: $(TESTDIR)/index.js
	$(NODE) tests/smoke.mjs $(TESTDIR)/index.js $(TESTDIR)/smoke.png

.PHONY: test

# Native build (Linux): the checks below, and the binary for small ARM devices.
HOSTCC  ?= gcc
NATDIR   = build/native$(NATSUFFIX)
NATFLAGS = -O2 -g -Iengine -Igame -Iplatform/native -Iplatform/web/include -DFEATURE_SOUND -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 \
	   -D_GNU_SOURCE -fcommon -fsigned-char -Werror=implicit-function-declaration \
	   -Werror=int-conversion -Werror=incompatible-pointer-types $(NATEXTRA)
NATOBJ   = $(addprefix $(NATDIR)/engine/,$(addsuffix .o,$(ENGINE_SRC))) $(addprefix $(NATDIR)/game/,$(addsuffix .o,$(GAME_SRC)))

$(NATDIR)/engine/%.o: engine/%.c $(GAME_HDR)
	@mkdir -p $(dir $@)
	$(HOSTCC) $(NATFLAGS) -c $< -o $@
$(NATDIR)/game/%.o: game/%.c $(GAME_HDR)
	@mkdir -p $(dir $@)
	$(HOSTCC) $(NATFLAGS) -Wall -Wno-unknown-pragmas -c $< -o $@

$(NATDIR)/gridhollow: $(NATOBJ) platform/native/gh_native.c platform/native/gh_native.h
	$(HOSTCC) $(NATFLAGS) $(NATOBJ) platform/native/gh_native.c -lm -o $@
$(NATDIR)/%: tests/%.c tests/bot.c.inc tests/bot.h $(NATOBJ) platform/native/gh_native.c platform/native/gh_native.h
	$(HOSTCC) $(NATFLAGS) -DGH_NO_MAIN $< $(NATOBJ) platform/native/gh_native.c -lm -o $@

check: $(NATDIR)/check $(NATDIR)/play $(WAD)
	tests/run_checks.sh $(NATDIR) $(WAD)
.PHONY: check

# The small-screen binary itself, fed key events and drawing to a 320x170 file.
check-device: $(NATDIR)/gridhollow $(WAD)
	python3 tests/device.py $(NATDIR)/gridhollow $(WAD)
.PHONY: check-device

# Processor time per turn on the small screen (see docs/targets.md).
cost: $(NATDIR)/cost $(WAD)
	$(NATDIR)/cost $(WAD)
.PHONY: cost

native: $(NATDIR)/gridhollow
.PHONY: native
