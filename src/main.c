#include "common.h"
#include "globals.h"
#include "ns.h"
#include "pad.h"
#include "gfx.h"
#include "misc.h"
#include "gool.h"
#include "level.h"
#include "slst.h"
#include "solid.h"
#include "pbak.h"
#include "audio.h"
#include "midi.h"
#include "title.h"
#include "ptbr.h"
#include "save.h"
#include "subtitles.h"

#ifdef PSX
#include "psx/init.h"
#include "psx/gpu.h"
#include "psx/r3000a.h"
#else
#include "pc/init.h"
#include "pc/time.h"
#include "pc/gfx/gl.h"
#include "pc/gfx/soft.h" // for ext only
#endif

/* .data */
const ns_subsystem subsys[21] = {
#ifdef PSX
  { .name = "NONE", .init =      GpuSetupPrims, .init2 =                  0, .on_load =          0, .unsued = 0, .kill =            GpuKill },
#else
  { .name = "NONE", .init =       GLSetupPrims, .init2 =                  0, .on_load =          0, .unused = 0, .kill =             GLKill },
#endif
  { .name = "SVTX", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "TGEO", .init =                  0, .init2 =                  0, .on_load = TgeoOnLoad, .unused = 0, .kill =                  0 },
  { .name = "WGEO", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "SLST", .init =           SlstInit, .init2 =                  0, .on_load =          0, .unused = 0, .kill =           SlstKill },
  { .name = "TPAG", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "LDAT", .init =                  0, .init2 =           LdatInit, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "ZDAT", .init =                  0, .init2 =                  0, .on_load = ZdatOnLoad, .unused = 0, .kill =                  0 },
  { .name = "CPAT", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "BINF", .init =           BinfInit, .init2 =                  0, .on_load =          0, .unused = 0, .kill =           BinfKill },
  { .name = "OPAT", .init = GoolInitAllocTable, .init2 =        GoolInitLid, .on_load =          0, .unused = 0, .kill = GoolKillAllocTable },
  { .name = "GOOL", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "ADIO", .init =          AudioInit, .init2 =                  0, .on_load =          0, .unused = 0, .kill =          AudioKill },
  { .name = "MIDI", .init =           MidiInit, .init2 =                  0, .on_load =          0, .unused = 0, .kill =           MidiKill },
  { .name = "INST", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "IMAG", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "LINK", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "MDAT", .init =          TitleInit, .init2 = TitleLoadNextState, .on_load = MdatOnLoad, .unused = 0, .kill =          TitleKill },
  { .name = "IPAL", .init =                  0, .init2 =                  0, .on_load =          0, .unused = 0, .kill =                  0 },
  { .name = "PBAK", .init =           PbakInit, .init2 =                  0, .on_load =          0, .unused = 0, .kill =           PbakKill }
};
/* .sdata */
int wgeom_disabled = 0;         /* 800563FC; gp[0x0]  */
int paused = 0;                 /* 80056400; gp[0x1]  */
int pause_status = 0;           /* 8005640C; gp[0x4]  */
int use_cd = 1;                 /* 80056410; gp[0x5]  */
int done = 0;                   /* 80056428; gp[0xB]  */
/* .sbss */
ticks_t pause_stamp;            /* 800565B8; gp[0x6F] */
ticks_t pause_draw_stamp;       /* 800565BC; gp[0x70] */

extern ns_struct ns;
extern pad pads[2];
extern lid_t cur_lid, next_lid;
extern entry *cur_zone;
extern gool_object *crash;
extern eid_t crash_eid;
extern gool_handle handles[8];
extern int bonus_return;
extern level_state savestate;

#ifdef CFLAGS_EXTENSIONS
#include "ext/ext.h"

extern zone_path *cur_path;
extern uint32_t cur_progress;
extern zone_query cur_zone_query;
extern uint32_t *wall_bitmap;
extern gool_bound object_bounds[96];
extern int object_bound_count;

static int start_hwpersp = 0;

void ExtInit() {
  ext_config.fps_mode = 1; /* 60 FPS suave por padrao (ajustavel em Esc: 30 / 60 / 120 / Sem Limite) */
  ext_config.enable_hwpersp = start_hwpersp;
  ext_config.use_title_font = 1;
}
#endif

#ifdef PSX
extern gfx_context_db context;
extern int ticks_elapsed;
#define draw_stamp context.c2_p->draw_stamp
#define ot context.c2_p->ot
#else
extern gl_context context;
#define draw_stamp context.draw_stamp
#define ot context.ot
#endif

void CoreLoop(lid_t lid);

#ifdef _WIN32
#include <windows.h>
static LONG WINAPI CrashDiagFilter(EXCEPTION_POINTERS *ep) {
  uintptr_t addr = (uintptr_t)ep->ExceptionRecord->ExceptionAddress;
  uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
  HMODULE mod = NULL;
  char modname[260] = "unknown";
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         (LPCSTR)addr, &mod) && mod) {
    GetModuleFileNameA(mod, modname, sizeof(modname));
  }
  fprintf(stderr, "CRASH CODE=0x%08lX ADDR=0x%08lX BASE=0x%08lX RVA_BASE400K=0x%08lX MOD=%s\n",
    ep->ExceptionRecord->ExceptionCode,
    (unsigned long)addr,
    (unsigned long)base,
    (unsigned long)(addr - base + 0x400000u),
    modname);
  fflush(stderr);
  return EXCEPTION_EXECUTE_HANDLER;
}
#endif

static int max_test_frames = 0;
static int test_flow_mode = 0;
static int test_save_mode = 0;

static int RunSaveSelfTest(void) {
  save_summary_t sum;
  int ok = 1;

  LevelInitGlobals();
  SaveInit();

  level_count = 7;
  levels_unlocked = 7;
  cur_map_level = 6;
  item_pool1 = 0x00000007u;
  gem_count = 3;
  key_count = 1;
  percent_complete = 24;
  life_count = (9 << 8);
  fruit_count = (42 << 8);

  if (!SaveWriteSlot(SAVE_SLOT_MANUAL_3)) ok = 0;
  if (!SaveGetSlotSummary(SAVE_SLOT_MANUAL_3, &sum) || !sum.valid ||
      sum.s_levels != 7 || sum.s_gems != 3 || sum.s_keys != 1 || sum.s_lives != 9) {
    ok = 0;
  }

  LevelInitGlobals();
  if (!SaveLoadSlot(SAVE_SLOT_MANUAL_3, 0)) ok = 0;
  if (level_count != 7 || levels_unlocked != 7 || cur_map_level != 6 ||
      gem_count != 3 || key_count != 1 || (life_count >> 8) != 9 || (fruit_count >> 8) != 42) {
    ok = 0;
  }

  if (CardControl(7, 0) != 0) ok = 0;
  if (CardControl(3, 0) != 0) ok = 0;
  LevelInitGlobals();
  if (CardControl(4, 0) != 0) ok = 0;
  if (level_count != 7 || gem_count != 3 || key_count != 1) ok = 0;

  printf("[TEST-SAVE] %s (lvl=%d gems=%d keys=%d lives=%d mc_parts=%d)\n",
    ok ? "PASS" : "FAIL", level_count, gem_count, key_count, life_count >> 8, card_part_count_ro);
  fflush(stdout);
  return ok ? 0 : 1;
}

//----- (80011D88) --------------------------------------------------------
int main(int argc, char **argv) {
#ifdef _WIN32
  SetUnhandledExceptionFilter(CrashDiagFilter);
#endif
  lid_t boot_lid = LID_BOOTLEVEL;
  int i;
  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--level") == 0 && i + 1 < argc) {
      boot_lid = (lid_t)strtoul(argv[++i], 0, 0);
    }
    else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
      max_test_frames = atoi(argv[++i]);
    }
    else if (strcmp(argv[i], "--log-text") == 0) {
      ptbr_log_enabled = 1;
    }
    else if (strcmp(argv[i], "--test-flow") == 0) {
      test_flow_mode = 1;
      ptbr_log_enabled = 1;
      max_test_frames = 350;
    }
    else if (strcmp(argv[i], "--test-save") == 0) {
      test_save_mode = 1;
    }
    else if (strcmp(argv[i], "--hwpersp") == 0) {
      start_hwpersp = 1;
    }
    else if (strcmp(argv[i], "--trace-audio") == 0) {
      subtitles_trace_audio = 1;
    }
  }
  if (test_save_mode) {
    return RunSaveSelfTest();
  }
#ifdef PSX
  use_cd = 1;
#else
  use_cd = 0;
#endif
  init();
  CoreLoop(boot_lid);
  _kill();
  return 0;
}

//----- (80011DD0) --------------------------------------------------------
void CoreObjectsCreate() {
  PadUpdate();
  pause_obj = 0;
  if (cur_lid == LID_TITLE) { /* title level? */
    NSOpen(&ns.ldat->exec_map[4], 0, 1);
    NSOpen(&ns.ldat->exec_map[52], 0, 1);
  }
  else if (cur_lid == LID_LEVELEND) { /* level completion screen? */
    NSOpen(&ns.ldat->exec_map[29], 0, 1);
    NSOpen(&ns.ldat->exec_map[30], 0, 1);
    NSOpen(&ns.ldat->exec_map[3], 0, 1);
  }
  else if (cur_lid != LID_INTRO && cur_lid != LID_GAMEWIN) { /* not intro or ending? */
    life_hud = GoolObjectCreate(&handles[1], 4, 0, 0, 0, 0);
    fruit_hud = GoolObjectCreate(&handles[1], 4, 1, 0, 0, 0);
    pickup_hud = GoolObjectCreate(&handles[1], 4, 5, 0, 0, 0);
    NSOpen(&ns.ldat->exec_map[0], 0, 1);
    NSOpen(&ns.ldat->exec_map[5], 0, 1);
    NSOpen(&ns.ldat->exec_map[29], 0, 1);
    if (cur_lid != LID_THEGREATHALL) /* not the great hall? */
      NSOpen(&ns.ldat->exec_map[34], 0, 1); /* load boxes code */
    NSOpen(&ns.ldat->exec_map[3], 0, 1);
    NSOpen(&ns.ldat->exec_map[4], 0, 1);
  }
  LevelInitMisc(1);
}

//----- (80011FC4) --------------------------------------------------------
void CoreLoop(lid_t lid) {
  int is_pause_lid, can_pause;
  zone_header *header;
  uint32_t arg;
  int bonus_return2;
#ifndef PSX
  ticks_t ticks_elapsed;
#endif
#ifdef CFLAGS_EXTENSIONS
  int prev_hwpersp;

  prev_hwpersp = 0;
  ExtInit();
#endif
  LevelInitGlobals();
#ifndef PSX
  SaveInit();
  SubtitlesInit();
#endif
  NSInit(&ns, lid);
  CoreObjectsCreate();
  int flow_frame = 0;
  do {
    if (test_flow_mode) {
      flow_frame++;
      if (flow_frame == 20)  { printf("[FLOW] Main Menu (state 5)\n"); fflush(stdout); title_state = 5; }
      if (flow_frame == 70)  { printf("[FLOW] World Map (state 15)\n"); fflush(stdout); title_state = 15; }
      if (flow_frame == 120) { printf("[FLOW] Password (state 13)\n"); fflush(stdout); title_state = 13; }
      if (flow_frame == 170) { printf("[FLOW] Load Game (state 14)\n"); fflush(stdout); title_state = 14; }
      if (flow_frame == 220) { printf("[FLOW] Transition -> N. Sanity Beach (0x9)\n"); fflush(stdout); next_lid = LID_NSANITYBEACH; }
      if (flow_frame == 260) { printf("[FLOW] Transition -> Level End (0x2d)\n"); fflush(stdout); next_lid = LID_LEVELEND; }
      if (flow_frame == 300) { printf("[FLOW] Transition -> Title/Map (0x19)\n"); fflush(stdout); next_lid = LID_TITLE; }
    }
    lid = ns.ldat->lid;
    is_pause_lid = lid != LID_TITLE && lid != LID_LEVELEND && lid != LID_INTRO;
    can_pause = (pbak_state == 0) && ((is_pause_lid && title_pause_state != -1) || title_pause_state > 0);
    if ((pads[0].tapped & 0x800) && can_pause) {
      if ((paused = 1 - paused)) {
        if (!pause_obj) {
          pause_obj = GoolObjectCreate(&handles[7], 4, 4, 0, 0, 0);
          if (!ISERRORCODE(pause_obj)) {
            pause_status = 1;
#ifndef PSX
            ticks_elapsed = GetTicksElapsed();
#endif
            pause_stamp = ticks_elapsed;
            pause_draw_stamp = draw_stamp;
          }
          else {
            pause_status = 0;
            paused = 0;
            pause_obj = 0;
          }
        }
      }
      else if (pause_obj) { /* pause screen object exists? */
        arg = 0;
        GoolSendEvent(0, pause_obj, 0xC00, 1, &arg); /* send resume/kill? event to pause screen object */
        pause_obj = 0;
        pause_status = -1;
        ticks_elapsed = pause_stamp;
        draw_stamp = pause_draw_stamp;
#ifndef PSX
        SetTicksElapsed(pause_stamp);
#endif
      }
    }
    else
      pause_status = 0;
    if (crash && crash_eid != EID_NONE) /* crash exists and there is a pbak entry to play? */
      PbakPlay(&crash_eid);
    if (next_lid == (lid_t)-1 && lid != LID_TITLE
      && (game_state == GAME_STATE_GAMEOVER
       || game_state == GAME_STATE_CONTINUE
       || game_state == 0x400))
      next_lid = LID_TITLE;
    if (next_lid != (lid_t)-1) {
      GoolSendToColliders(0, GOOL_EVENT_LEVEL_END, 0, 0, 0);
      if (next_lid == (lid_t)-2) {
        lid = savestate.lid;
        bonus_return = 1; /* i.e. loading nsf and there is a savestate to load */
        bonus_return2 = 1; /* LdatInit clears bonus_return so we need a persistent variant */
      }
      else {
        lid = next_lid;
        bonus_return = 0;
        bonus_return2 = 0;
      }
      ns.draw_skip_counter = 2;
#ifndef PSX
      SubtitlesClear();
#endif
      NSKill(&ns);
      paused = 0;
      if (lid == LID_TITLE) {
        respawn_count = 0;
        death_count = 0;
        cortex_count = 0;
        brio_count = 0;
        tawna_count = 0;
        checkpoint_id = -1;
      }
      NSInit(&ns, lid);
      CoreObjectsCreate();
      if (bonus_return2) {
        next_lid = -2;
        LevelSpawnObjects();
        next_lid = -1;
        LevelRestart(&savestate);
      }
      bonus_return = 0;
    }
#ifdef PSX
    NSUpdate(-1);
#endif
    LevelSpawnObjects();
    if (!paused && cur_zone && cur_zone->items[0]) {
      header = (zone_header*)cur_zone->items[0];
      if (header->flags & (ZONE_FLAG_DARK2 | ZONE_FLAG_LIGHTNING))
        ShaderParamsUpdate(0);
      /* if (!globals->paused) { ??? */
      if (header->flags & ZONE_FLAG_RIPPLE)
        ShaderParamsUpdateRipple(0);
      /* if (!globals->paused) ???*/
      CamUpdate();
    }
#ifdef CFLAGS_EXTENSIONS
    CamExApply();
    if (prev_hwpersp != ext_config.enable_hwpersp) {
      if (cur_zone && cur_zone->items[0] && cur_path)
        LevelUpdate(cur_zone, cur_path, cur_progress, 0);
      prev_hwpersp = ext_config.enable_hwpersp;
    }
#endif
    GfxUpdateMatrices();
    if (cur_zone && cur_zone->items[0]) {
      header = (zone_header*)cur_zone->items[0];
      if ((cur_display_flags & GOOL_FLAG_DISPLAY_WORLDS) && header->world_count && !wgeom_disabled) {
        if (header->flags & ZONE_FLAG_DARK2)
          GfxTransformWorldsDark2(ot);
        else if ((header->flags & ZONE_FLAG_FOG_LIGHTNING) == ZONE_FLAG_FOG_LIGHTNING)
          GfxTransformWorldsDark(ot);
        else if (header->flags & ZONE_FLAG_FOG)
          GfxTransformWorldsFog(ot);
        else if (header->flags & ZONE_FLAG_RIPPLE)
          GfxTransformWorldsRipple(ot);
        else if (header->flags & ZONE_FLAG_LIGHTNING)
          GfxTransformWorldsLightning(ot);
        else
          GfxTransformWorlds(ot);
      }
    }
    GoolUpdateObjects(!paused);
#ifdef CFLAGS_EXTENSIONS
    CamExRestore();
    if (ext_config.show_octrees)
      SwTransformZoneQuery(&cur_zone_query, ot, GLGetPrimsTail());
    if (ext_config.show_wallmap)
      SwDrawWallMap(wall_bitmap, ot, GLGetPrimsTail());
    if (ext_config.show_objbounds)
      SwTransformObjectBounds(object_bounds, object_bound_count, ot, GLGetPrimsTail());
#endif
#ifndef PSX
    GLClear();
#endif
    if (ns.ldat->lid == LID_TITLE)
      TitleUpdate(ot);
#ifndef PSX
    SaveUpdate();
#endif
#ifdef PSX
    GpuUpdate();
#else
    GLUpdate();
#endif
  } while (!done && (!max_test_frames || --max_test_frames > 0));
  cur_display_flags = 0;
#ifdef PSX
  GpuUpdate();
  GpuUpdate();
#endif
  NSKill(&ns);
}
