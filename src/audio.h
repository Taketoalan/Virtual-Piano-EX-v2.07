/*
 * Virtual Piano EX v2.07
 * Motor de audio: sintetizador polifonico sencillo sobre ALSA.
 */
#ifndef AUDIO_H
#define AUDIO_H

#include <glib.h>

/* Abre el dispositivo ALSA por defecto y arranca el hilo de mezcla.
 * Devuelve FALSE si no hay audio disponible (la aplicacion sigue
 * funcionando en modo silencioso). */
gboolean audio_init(void);
void     audio_shutdown(void);
gboolean audio_available(void);

void audio_note_on(int midi_note, float velocity);
void audio_note_off(int midi_note);
void audio_all_off(void);

void  audio_set_volume(float volume); /* 0.0 .. 1.0 */
float audio_get_volume(void);

#endif /* AUDIO_H */
