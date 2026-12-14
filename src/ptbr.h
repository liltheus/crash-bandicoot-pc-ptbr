#ifndef _PTBR_H_
#define _PTBR_H_

extern int ptbr_log_enabled;

/* Translates a GOOL format/display string from English to PT-BR
 * using only characters supported by Crash Bandicoot's original Fon0T font.
 */
const char *PtBrTranslate(const char *orig);

#endif /* _PTBR_H_ */
