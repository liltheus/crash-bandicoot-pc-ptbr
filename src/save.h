#ifndef _SAVE_H_
#define _SAVE_H_

#include "common.h"

#define SAVE_SLOT_AUTOSAVE  0
#define SAVE_SLOT_QUICKSAVE 1
#define SAVE_SLOT_MANUAL_1  2
#define SAVE_SLOT_MANUAL_2  3
#define SAVE_SLOT_MANUAL_3  4
#define SAVE_SLOT_COUNT     5

#define SAVE_MC_SLOTS       15

typedef struct {
  int valid;
  int s_levels;
  int s_unlocked;
  int s_map_level;
  int s_gems;
  int s_keys;
  int s_percent;
  int s_lives;
  int s_fruits;
} save_summary_t;

extern int save_autosave_enabled;
extern int save_keep_lives;

void SaveInit(void);
void SaveUpdate(void);

/* Save / Load PC slots (0=autosave, 1=quicksave, 2..4=manual slots 1..3) */
int SaveWriteSlot(int slot);
int SaveLoadSlot(int slot, int go_to_map);
int SaveGetSlotSummary(int slot, save_summary_t *out);
void SaveFormatSlotText(int slot, char *buf, size_t maxlen);

/* Toast notification shown briefly on screen even when Esc menu is closed */
void SaveNotify(const char *msg);
const char *SaveGetNotification(void);

/* Real PC implementation of PS1 Memory Card CardControl(op, part_idx) */
int CardControl(int op, int part_idx);

#endif /* _SAVE_H_ */
