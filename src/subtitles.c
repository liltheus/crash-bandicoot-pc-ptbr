#include "subtitles.h"
#include "pc/time.h"

#include <stdio.h>
#include <string.h>

int subtitles_enabled = 1;
int subtitles_trace_audio = 0;
int subtitles_dump_voices = 0;

typedef struct {
  double delay_sec;
  double duration_sec;
  const char *speaker;
  const char *line1;
  const char *line2;
} subtitle_beat_t;

typedef struct {
  const char *eid;
  int beat_count;
  subtitle_beat_t beats[3];
} subtitle_cue_t;

/* Legendas em PT-BR sincronizadas com os EIDs de voz do Crash Bandicoot (PS1 PAL).
 * Usa caracteres ASCII limpos compativeis com a fonte Fon0T do jogo.
 */
static const subtitle_cue_t subtitle_cues[] = {
  /* === CUTSCENE DE ABERTURA (LID_INTRO 0x38) === */
  {
    "b01UA", 1, {
      { 0.0, 4.6, "DR. NITRUS BRIO", "MAS DR. CORTEX, AINDA NAO DESCOBRIMOS", "A CAUSA DAS FALHAS ANTERIORES!" }
    }
  },
  {
    "c01UA", 3, {
      { 0.0, 3.4, "DR. NEO CORTEX", "IDIOTA! ESTE BANDICOOT SERA MEU GENERAL", "E LIDERARA MEUS COMANDOS CORTEX..." },
      { 3.4, 3.4, "DR. NEO CORTEX", "...PARA A DOMINACAO MUNDIAL!", 0 },
      { 6.8, 3.4, "DR. NEO CORTEX", "DESTA VEZ, EU REINAREI TRIUNFANTE!", 0 }
    }
  },
  {
    "c02UA", 2, {
      { 0.0, 2.3, "DR. NEO CORTEX", "ESTAMOS MAIS PERTO DO QUE NUNCA!", 0 },
      { 2.3, 2.5, "DR. NEO CORTEX", "RAPIDO! PARA DENTRO DO VORTICE!", 0 }
    }
  },
  {
    "b02UA", 2, {
      { 0.0, 3.1, "DR. NITRUS BRIO", "MAS DR. CORTEX, O VORTICE NAO ESTA PRONTO!", 0 },
      { 3.1, 3.3, "DR. NITRUS BRIO", "NAO FAZEMOS IDEIA DO QUE ELE PODE FAZER!", 0 }
    }
  },
  {
    "c03UA", 1, {
      { 0.0, 4.3, "DR. NEO CORTEX", "FALHA DE NOVO! CAPTUREM-NO!", 0 }
    }
  },
  {
    "c04UA", 1, {
      { 0.0, 3.4, "DR. NEO CORTEX", "PREPAREM A BANDICOOT FEMEA...", 0 }
    }
  },
  {
    "uhoUA", 1, {
      { 0.0, 1.3, "CRASH", "UH-OH!", 0 }
    }
  },
  /* === TELA DE GAME OVER (LID_TITLE 0x19) === */
  {
    "go1pA", 1, {
      { 0.0, 2.6, "DR. NEO CORTEX", "MWA HA HA HA HA!", 0 }
    }
  },
  {
    "go2pA", 1, {
      { 0.0, 2.6, "DR. NEO CORTEX", "FIM DE JOGO, BANDICOOT!", 0 }
    }
  },
  /* === LUTA FINAL CONTRA DR. NEO CORTEX (LID_CORTEX 0x1F) & FINAL (0x39) === */
  {
    "takvA", 1, {
      { 0.0, 1.8, "DR. NEO CORTEX", "TOME ISSO!", 0 }
    }
  },
  {
    "tk2vA", 1, {
      { 0.0, 1.8, "DR. NEO CORTEX", "SEGURE ESSA!", 0 }
    }
  },
  {
    "madvA", 1, {
      { 0.0, 2.2, "DR. NEO CORTEX", "GRRR! BANDICOOT INSOLENTE!", 0 }
    }
  },
  {
    "sctvA", 1, {
      { 0.0, 2.4, "DR. NEO CORTEX", "NAAAAAO!", 0 }
    }
  },
  { 0, 0, { { 0, 0, 0, 0, 0 } } }
};

static const subtitle_cue_t *active_cue = 0;
static ticks_t active_start_tick = 0;
static double active_total_sec = 0.0;

void SubtitlesInit(void) {
  active_cue = 0;
  active_start_tick = 0;
  active_total_sec = 0.0;
}

void SubtitlesClear(void) {
  active_cue = 0;
  active_start_tick = 0;
  active_total_sec = 0.0;
}

void SubtitlesOnVoice(const char *eid_str, size_t adpcm_bytes, int pitch) {
  int i, b;
  double samples, freq, est_sec;

  if (!eid_str || !eid_str[0]) return;

  samples = (double)((adpcm_bytes / 16) * 28);
  freq = (pitch > 0) ? (44100.0 * ((double)pitch / 4096.0)) : 11025.0;
  est_sec = (freq > 100.0) ? (samples / freq) : 0.0;

  if (subtitles_trace_audio) {
    printf("[VOICE] eid=%s bytes=%u pitch=0x%X est=%.2fs tick=%.1f\n",
      eid_str, (unsigned)adpcm_bytes, pitch, est_sec, (double)GetTicksMonotonic());
    fflush(stdout);
  }

  for (i = 0; subtitle_cues[i].eid != 0; i++) {
    if (strcmp(subtitle_cues[i].eid, eid_str) == 0) {
      const subtitle_cue_t *cue = &subtitle_cues[i];
      double max_end = 0.0;
      for (b = 0; b < cue->beat_count; b++) {
        double end_t = cue->beats[b].delay_sec + cue->beats[b].duration_sec;
        if (end_t > max_end) max_end = end_t;
      }
      active_cue = cue;
      active_start_tick = GetTicksMonotonic();
      active_total_sec = max_end;
      return;
    }
  }
}

int SubtitlesGetActive(subtitle_active_t *out) {
  double elapsed_sec;
  int b;

  if (!subtitles_enabled || !active_cue || !out)
    return 0;

  /* GetTicksMonotonic() roda a ~1037.6 ticks/segundo em pc/time.c */
  elapsed_sec = (double)(GetTicksMonotonic() - active_start_tick) / 1037.6;
  if (elapsed_sec < 0.0 || elapsed_sec > active_total_sec) {
    active_cue = 0;
    return 0;
  }

  for (b = active_cue->beat_count - 1; b >= 0; b--) {
    const subtitle_beat_t *bt = &active_cue->beats[b];
    if (elapsed_sec >= bt->delay_sec && elapsed_sec <= bt->delay_sec + bt->duration_sec) {
      out->speaker = bt->speaker;
      out->line1 = bt->line1;
      out->line2 = bt->line2;
      return 1;
    }
  }
  return 0;
}
