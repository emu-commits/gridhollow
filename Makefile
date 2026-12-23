# Gridhollow web build (Emscripten). Runs in GitHub Actions; see .github/workflows/pages.yml.
#   make            -> dist/index.html, index.js, index.wasm, index.data
#   make WAD=path   -> use a different IWAD (default: build/freedoom1.wad from tools/fetch-freedoom.sh)

CC      = emcc
RESX   ?= 320
RESY   ?= 200
WAD    ?= build/freedoom1.wad
OBJDIR  = build/obj
OUTDIR  = dist

ENGINE_SRC = dummy am_map doomdef doomstat dstrings d_event d_items d_iwad d_loop d_main d_mode d_net \
  f_finale f_wipe g_game hu_lib hu_stuff info i_cdmus i_endoom i_joystick i_scale i_sound i_system i_timer \
  memio m_argv m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc m_random p_ceilng p_doors p_enemy \
  p_floor p_inter p_lights p_map p_maputl p_mobj p_plats p_pspr p_saveg p_setup p_sight p_spec p_switch \
  p_telept p_tick p_user r_bsp r_data r_draw r_main r_plane r_segs r_sky r_things sha1 sounds statdump \
  st_lib st_stuff s_sound tables v_video wi_stuff w_checksum w_file w_main w_wad z_zone w_file_stdc \
  i_input i_video doomgeneric

OBJS = $(addprefix $(OBJDIR)/engine/,$(addsuffix .o,$(ENGINE_SRC))) $(OBJDIR)/platform/gh_web.o $(OBJDIR)/platform/gh_sound.o \
  $(OBJDIR)/game/gh_turn.o $(OBJDIR)/game/gh_monster.o

CFLAGS  += -O2 -Iengine -Igame -Iplatform/web/include -DFEATURE_SOUND -DDOOMGENERIC_RESX=$(RESX) -DDOOMGENERIC_RESY=$(RESY) \
	       -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types \
	       -Wno-unused-value -Wno-pointer-sign -Wno-parentheses -Wno-dangling-else
LDFLAGS += -O2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=32MB -sEXIT_RUNTIME=0 \
	       -sEXPORTED_FUNCTIONS=_main,_gh_key,_gh_state,_gh_select_weapon,_gh_test -sENVIRONMENT=web \
	       --shell-file web/shell.html --preload-file $(WAD)@freedoom1.wad

all: $(OUTDIR)/index.html

$(OUTDIR)/index.html: $(OBJS) web/shell.html $(WAD)
	@mkdir -p $(OUTDIR)
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	cp web/manifest.webmanifest web/icon.svg $(OUTDIR)/
	touch $(OUTDIR)/.nojekyll

$(WAD):
	tools/fetch-freedoom.sh build

$(OBJDIR)/engine/%.o: engine/%.c game/gh_mobj.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/platform/%.o: platform/web/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/game/%.o: game/%.c game/gh_turn.h game/gh_monster.h game/gh_mobj.h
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
	  -sEXPORTED_FUNCTIONS=_main,_gh_key,_gh_state,_gh_select_weapon,_gh_test -sENVIRONMENT=node -sMODULARIZE=1 --preload-file $(WAD)@freedoom1.wad -o $@

test: $(TESTDIR)/index.js
	$(NODE) tests/smoke.mjs $(TESTDIR)/index.js $(TESTDIR)/smoke.png

.PHONY: test
