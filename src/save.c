#include "save.h"
#include "globals.h"
#include "level.h"
#include "pc/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define SAVE_MAGIC   0x31534243u /* "CBS1" */
#define SAVE_VERSION 1u

typedef struct {
  uint32_t magic;
  uint32_t version;
  int32_t  s_level_count;
  int32_t  s_levels_unlocked;
  int32_t  s_cur_map_level;
  int32_t  s_saved_level_count;
  uint32_t s_item_pool1;
  uint32_t s_item_pool2;
  uint32_t s_saved_item_pool1;
  uint32_t s_saved_item_pool2;
  int32_t  s_gem_count;
  int32_t  s_key_count;
  uint32_t s_percent_complete;
  int32_t  s_life_count;
  int32_t  s_init_life_count;
  int32_t  s_fruit_count;
  int32_t  s_mono;
  uint32_t s_sfx_vol;
  uint32_t s_mus_vol;
  uint32_t s_dword_8006190C;
  uint32_t checksum;
} pc_save_data_t;

extern lid_t cur_lid, next_lid;

int save_autosave_enabled = 1;
int save_keep_lives = 1;

static char save_dir[1024] = "save";
static int save_inited = 0;

/* Toast state */
static char toast_msg[128] = "";
static ticks_t toast_until = 0;

/* Auto-save progress tracking */
static int last_auto_levels = 1;
static uint32_t last_auto_pool1 = 0;
static uint32_t last_auto_pool2 = 0;

/* Virtual Memory Card tracking */
static int mc_last_slot = -1;

/* In-memory summary cache so ImGui updates do not poll disk every frame */
static save_summary_t slot_cache[SAVE_SLOT_COUNT];
static int slot_cache_valid = 0;

static void SaveRefreshSlotCache(void);

static uint32_t SaveComputeChecksum(const pc_save_data_t *d) {
  const uint8_t *p = (const uint8_t*)d;
  size_t len = sizeof(pc_save_data_t) - sizeof(uint32_t);
  uint32_t h = 0x12345678u;
  size_t i;
  for (i = 0; i < len; i++) {
    h = (h * 33u) ^ p[i];
  }
  return h;
}

static int CountBits32(uint32_t v) {
  int c = 0;
  while (v) {
    c += (int)(v & 1u);
    v >>= 1;
  }
  return c;
}

static void EnsureSaveDir(void) {
  if (save_inited) return;
  save_inited = 1;
#ifdef _WIN32
  {
    char exe_path[1024];
    DWORD n = GetModuleFileNameA(NULL, exe_path, sizeof(exe_path) - 1);
    if (n > 0 && n < sizeof(exe_path)) {
      char *slash;
      exe_path[n] = 0;
      slash = strrchr(exe_path, '\\');
      if (!slash) slash = strrchr(exe_path, '/');
      if (slash) {
        *slash = 0;
        snprintf(save_dir, sizeof(save_dir), "%s\\save", exe_path);
      }
    }
    CreateDirectoryA(save_dir, NULL);
  }
#else
  snprintf(save_dir, sizeof(save_dir), "./save");
  mkdir(save_dir, 0755);
#endif
}

static void GetSlotPath(int slot, char *out, size_t maxlen) {
  const char *name;
  EnsureSaveDir();
  switch (slot) {
  case SAVE_SLOT_AUTOSAVE:  name = "autosave.sav";  break;
  case SAVE_SLOT_QUICKSAVE: name = "quicksave.sav"; break;
  case SAVE_SLOT_MANUAL_1:  name = "slot1.sav";     break;
  case SAVE_SLOT_MANUAL_2:  name = "slot2.sav";     break;
  case SAVE_SLOT_MANUAL_3:  name = "slot3.sav";     break;
  default:                  name = "slot1.sav";     break;
  }
#ifdef _WIN32
  snprintf(out, maxlen, "%s\\%s", save_dir, name);
#else
  snprintf(out, maxlen, "%s/%s", save_dir, name);
#endif
}

static void GetMcSlotPath(int idx, char *out, size_t maxlen) {
  EnsureSaveDir();
  if (idx < 0) idx = 0;
  if (idx >= SAVE_MC_SLOTS) idx = SAVE_MC_SLOTS - 1;
#ifdef _WIN32
  snprintf(out, maxlen, "%s\\memcard_%02d.sav", save_dir, idx);
#else
  snprintf(out, maxlen, "%s/memcard_%02d.sav", save_dir, idx);
#endif
}

static void CaptureCurrentState(pc_save_data_t *d) {
  int lv;
  memset(d, 0, sizeof(*d));
  d->magic = SAVE_MAGIC;
  d->version = SAVE_VERSION;
  lv = level_count;
  if (levels_unlocked > lv) lv = levels_unlocked;
  if (lv < 1) lv = 1;
  d->s_level_count = lv;
  d->s_levels_unlocked = lv;
  d->s_cur_map_level = (cur_map_level >= 1 && cur_map_level <= 32) ? cur_map_level : lv;
  d->s_saved_level_count = lv;
  d->s_item_pool1 = item_pool1;
  d->s_item_pool2 = item_pool2;
  d->s_saved_item_pool1 = item_pool1;
  d->s_saved_item_pool2 = item_pool2;
  d->s_gem_count = gem_count;
  d->s_key_count = key_count;
  d->s_percent_complete = percent_complete;
  d->s_life_count = (life_count >= (1 << 8)) ? life_count : (4 << 8);
  d->s_init_life_count = (init_life_count >= (1 << 8)) ? init_life_count : (4 << 8);
  d->s_fruit_count = fruit_count;
  d->s_mono = mono;
  d->s_sfx_vol = sfx_vol;
  d->s_mus_vol = mus_vol;
  d->s_dword_8006190C = dword_8006190C;
  d->checksum = SaveComputeChecksum(d);
}

static int WriteSaveFile(const char *path, const pc_save_data_t *d) {
  FILE *f = fopen(path, "wb");
  size_t written;
  if (!f) return 0;
  written = fwrite(d, 1, sizeof(*d), f);
  fclose(f);
  return written == sizeof(*d);
}

static int ReadSaveFile(const char *path, pc_save_data_t *d) {
  FILE *f = fopen(path, "rb");
  size_t n;
  if (!f) return 0;
  n = fread(d, 1, sizeof(*d), f);
  fclose(f);
  if (n != sizeof(*d)) return 0;
  if (d->magic != SAVE_MAGIC || d->version != SAVE_VERSION) return 0;
  if (d->checksum != SaveComputeChecksum(d)) return 0;
  return 1;
}

static void ApplyLoadedState(const pc_save_data_t *d, int go_to_map) {
  int lv = d->s_level_count > 0 ? d->s_level_count : 1;

  LevelResetGlobals(1);
  level_count = lv;
  levels_unlocked = (d->s_levels_unlocked >= lv) ? d->s_levels_unlocked : lv;
  saved_level_count = lv;
  cur_map_level = (d->s_cur_map_level >= 1 && d->s_cur_map_level <= 32) ? d->s_cur_map_level : lv;
  item_pool1 = d->s_item_pool1;
  item_pool2 = d->s_item_pool2;
  saved_item_pool1 = d->s_item_pool1;
  saved_item_pool2 = d->s_item_pool2;
  gem_count = d->s_gem_count;
  key_count = d->s_key_count;
  percent_complete = d->s_percent_complete;
  dword_8006190C = d->s_dword_8006190C;
  mono = d->s_mono;
  sfx_vol = d->s_sfx_vol;
  mus_vol = d->s_mus_vol;

  if (save_keep_lives && d->s_life_count >= (1 << 8)) {
    init_life_count = d->s_life_count;
    life_count = d->s_life_count;
  }
  else {
    init_life_count = (d->s_init_life_count >= (1 << 8)) ? d->s_init_life_count : (4 << 8);
    life_count = init_life_count;
  }
  fruit_count = d->s_fruit_count;

  /* Atualiza baseline do auto-save para nao disparar auto-save duplicado logo ao carregar */
  last_auto_levels = lv;
  last_auto_pool1 = item_pool1;
  last_auto_pool2 = item_pool2;

  if (go_to_map) {
    game_state = GAME_STATE_PLAYING;
    title_state = 15; /* Mapa da Ilha */
    saved_title_state = 15;
    next_lid = LID_TITLE;
  }
}

void SaveNotify(const char *msg) {
  if (!msg) return;
  snprintf(toast_msg, sizeof(toast_msg), "%s", msg);
  /* ~3.2 segundos (1s ~ 1037.6 ticks em pc/time.c) */
  toast_until = GetTicksMonotonic() + 3300.0;
}

const char *SaveGetNotification(void) {
  if (!toast_msg[0]) return 0;
  if (GetTicksMonotonic() > toast_until) {
    toast_msg[0] = 0;
    return 0;
  }
  return toast_msg;
}

int SaveWriteSlot(int slot) {
  char path[1024];
  pc_save_data_t d;

  GetSlotPath(slot, path, sizeof(path));
  CaptureCurrentState(&d);
  if (!WriteSaveFile(path, &d)) {
    SaveNotify("ERRO AO SALVAR O JOGO!");
    return 0;
  }
  slot_cache_valid = 0;
  SaveRefreshSlotCache();
  if (slot == SAVE_SLOT_AUTOSAVE)
    SaveNotify("AUTO-SAVE SALVO!");
  else if (slot == SAVE_SLOT_QUICKSAVE)
    SaveNotify("SAVE RAPIDO SALVO (F5)!");
  else {
    char msg[64];
    snprintf(msg, sizeof(msg), "JOGO SALVO NO SLOT %d!", slot - SAVE_SLOT_MANUAL_1 + 1);
    SaveNotify(msg);
  }
  return 1;
}

int SaveLoadSlot(int slot, int go_to_map) {
  char path[1024];
  pc_save_data_t d;

  GetSlotPath(slot, path, sizeof(path));
  if (!ReadSaveFile(path, &d)) {
    if (slot == SAVE_SLOT_QUICKSAVE)
      SaveNotify("NENHUM SAVE RAPIDO ENCONTRADO!");
    else if (slot == SAVE_SLOT_AUTOSAVE)
      SaveNotify("NENHUM AUTO-SAVE ENCONTRADO!");
    else
      SaveNotify("SLOT VAZIO!");
    return 0;
  }
  ApplyLoadedState(&d, go_to_map);
  if (slot == SAVE_SLOT_AUTOSAVE)
    SaveNotify("AUTO-SAVE CARREGADO!");
  else if (slot == SAVE_SLOT_QUICKSAVE)
    SaveNotify("SAVE RAPIDO CARREGADO (F8)!");
  else {
    char msg[64];
    snprintf(msg, sizeof(msg), "SLOT %d CARREGADO!", slot - SAVE_SLOT_MANUAL_1 + 1);
    SaveNotify(msg);
  }
  return 1;
}

static int SaveReadSlotSummaryFromDisk(int slot, save_summary_t *out) {
  char path[1024];
  pc_save_data_t d;

  memset(out, 0, sizeof(*out));
  GetSlotPath(slot, path, sizeof(path));
  if (!ReadSaveFile(path, &d))
    return 0;

  out->valid = 1;
  out->s_levels = d.s_level_count;
  out->s_unlocked = d.s_levels_unlocked;
  out->s_map_level = d.s_cur_map_level;
  out->s_gems = d.s_gem_count ? d.s_gem_count : CountBits32(d.s_item_pool1 & 0x03FFFFFFu);
  out->s_keys = d.s_key_count;
  out->s_percent = (int)d.s_percent_complete;
  out->s_lives = d.s_life_count >> 8;
  out->s_fruits = d.s_fruit_count >> 8;
  return 1;
}

static void SaveRefreshSlotCache(void) {
  int i;
  for (i = 0; i < SAVE_SLOT_COUNT; i++) {
    SaveReadSlotSummaryFromDisk(i, &slot_cache[i]);
  }
  slot_cache_valid = 1;
}

int SaveGetSlotSummary(int slot, save_summary_t *out) {
  if (slot < 0 || slot >= SAVE_SLOT_COUNT) {
    memset(out, 0, sizeof(*out));
    return 0;
  }
  if (!slot_cache_valid)
    SaveRefreshSlotCache();
  *out = slot_cache[slot];
  return out->valid;
}

void SaveFormatSlotText(int slot, char *buf, size_t maxlen) {
  save_summary_t s;
  const char *label;
  switch (slot) {
  case SAVE_SLOT_AUTOSAVE:  label = "AUTO-SAVE"; break;
  case SAVE_SLOT_QUICKSAVE: label = "RAPIDO";    break;
  case SAVE_SLOT_MANUAL_1:  label = "SLOT 1";    break;
  case SAVE_SLOT_MANUAL_2:  label = "SLOT 2";    break;
  case SAVE_SLOT_MANUAL_3:  label = "SLOT 3";    break;
  default:                  label = "SLOT";      break;
  }
  if (!SaveGetSlotSummary(slot, &s)) {
    snprintf(buf, maxlen, "%s: VAZIO", label);
    return;
  }
  snprintf(buf, maxlen, "%s: %02d FASES | %02d GEMAS | %d CHAVES | %d VIDAS (%d%%)",
    label, s.s_levels, s.s_gems, s.s_keys, s.s_lives, s.s_percent);
}

/* ================= VIRTUAL MEMORY CARD (CardControl) ================= */

static void McRefreshDirectory(void) {
  int i, count = 0;
  char path[1024];
  pc_save_data_t d;

  for (i = 0; i < SAVE_MC_SLOTS; i++) {
    card_partinfos[i] = 0;
  }

  for (i = 0; i < SAVE_MC_SLOTS; i++) {
    GetMcSlotPath(i, path, sizeof(path));
    if (ReadSaveFile(path, &d)) {
      uint32_t lv = (uint32_t)(d.s_level_count & 0x1F);
      uint32_t gm = (uint32_t)(d.s_gem_count & 0x1F);
      uint32_t ky = (uint32_t)(d.s_key_count & 0x3);
      uint32_t progress = (ky << 10) | (gm << 5) | lv;
      /* Bit 0: populado | Bits 1-2: 3 icones | Bit 3: Crash save | Bit 17: valido | Bits 5+: progresso */
      card_partinfos[count] = 1u | (3u << 1) | 8u | 0x20000u | (progress << 5);
      count++;
    }
  }

  card_part_count_ro = count;
  card_flags_ro = 0; /* Memory Card presente, formatado e sem erros */
}

void SaveInit(void) {
  EnsureSaveDir();
  McRefreshDirectory();
  slot_cache_valid = 0;
  SaveRefreshSlotCache();
  last_auto_levels = 1;
  last_auto_pool1 = 0;
  last_auto_pool2 = 0;
}

void SaveUpdate(void) {
  int cur_lv;
  if (!save_autosave_enabled) return;

  /* Dispara auto-save automaticamente sempre que o jogador avanca de fase,
   * conquista uma gema ou chave (ao entrar na tela de fim de fase ou no mapa)
   */
  cur_lv = level_count > levels_unlocked ? level_count : levels_unlocked;
  if (cur_lv <= 1 && item_pool1 == 0 && item_pool2 == 0) {
    last_auto_levels = 1;
    last_auto_pool1 = 0;
    last_auto_pool2 = 0;
    return;
  }
  if ((cur_lid == LID_TITLE && title_state == 15) || cur_lid == LID_LEVELEND) {
    if (cur_lv > last_auto_levels || item_pool1 != last_auto_pool1 || item_pool2 != last_auto_pool2) {
      last_auto_levels = cur_lv;
      last_auto_pool1 = item_pool1;
      last_auto_pool2 = item_pool2;
      SaveWriteSlot(SAVE_SLOT_AUTOSAVE);
    }
  }
}

int CardControl(int op, int part_idx) {
  char path[1024];
  pc_save_data_t d;
  int idx;

  EnsureSaveDir();

  /* GOOL passa indices ora como inteiro ora em ponto fixo (<< 8) */
  idx = (part_idx >= 0x100) ? (part_idx >> 8) : part_idx;
  if (idx < 0) idx = 0;
  if (idx >= SAVE_MC_SLOTS) idx = SAVE_MC_SLOTS - 1;

  switch (op) {
  case 0: /* init / alloc */
  case 1: /* free */
  case 2: /* clear flag 6 */
  case 10: /* force refresh */
    McRefreshDirectory();
    return 0;

  case 3: /* write part with idx */
    GetMcSlotPath(idx, path, sizeof(path));
    CaptureCurrentState(&d);
    if (WriteSaveFile(path, &d)) {
      mc_last_slot = idx;
      McRefreshDirectory();
      SaveWriteSlot(SAVE_SLOT_AUTOSAVE);
      SaveNotify("SALVO NO MEMORY CARD DO PC!");
      return 0;
    }
    card_flags_ro = 2; /* erro */
    return 1;

  case 4: /* read gool globals from part with idx */
    GetMcSlotPath(idx, path, sizeof(path));
    if (ReadSaveFile(path, &d)) {
      mc_last_slot = idx;
      ApplyLoadedState(&d, 0);
      card_flags_ro = 0;
      SaveNotify("MEMORY CARD CARREGADO!");
      return 0;
    }
    card_flags_ro = 2;
    return 1;

  case 5: /* format card (sempre ja pronto no PC) */
    McRefreshDirectory();
    return 0;

  case 6: /* update last saved game */
    if (mc_last_slot < 0) mc_last_slot = 0;
    GetMcSlotPath(mc_last_slot, path, sizeof(path));
    CaptureCurrentState(&d);
    if (WriteSaveFile(path, &d)) {
      McRefreshDirectory();
      SaveWriteSlot(SAVE_SLOT_AUTOSAVE);
      SaveNotify("SAVE ATUALIZADO!");
      return 0;
    }
    card_flags_ro = 2;
    return 1;

  case 7: /* check card ready (0 = pronto) */
    McRefreshDirectory();
    return 0;

  case 8: /* check timeout (0 = sem timeout) */
    return 0;

  case 9: /* reset last save filename */
    mc_last_slot = -1;
    return 0;

  default:
    return 0;
  }
}
