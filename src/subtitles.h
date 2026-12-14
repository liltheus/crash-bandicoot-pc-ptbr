#ifndef _SUBTITLES_H_
#define _SUBTITLES_H_

#include "common.h"

extern int subtitles_enabled;
extern int subtitles_trace_audio;
extern int subtitles_dump_voices;

typedef struct {
  const char *speaker;
  const char *line1;
  const char *line2;
} subtitle_active_t;

void SubtitlesInit(void);
void SubtitlesClear(void);
void SubtitlesOnVoice(const char *eid_str, size_t adpcm_bytes, int pitch);
int SubtitlesGetActive(subtitle_active_t *out);

#endif /* _SUBTITLES_H_ */
