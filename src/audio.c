#include "audio.h"

#include <alsa/asoundlib.h>
#include <glib.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define SAMPLE_RATE   44100
#define CHANNELS      2
#define PERIOD_FRAMES 512
#define MAX_VOICES    48
#define PARTIALS      4
#define TABLE_SIZE    2048

typedef struct {
    int    active;
    int    releasing;
    int    note;
    double phase[PARTIALS];
    double phase_inc[PARTIALS];
    float  partial_amp[PARTIALS];
    float  amp;
    float  velocity;
    float  attack_step;
    float  decay;
    int    attacking;
} Voice;

static snd_pcm_t       *pcm = NULL;
static pthread_t        audio_thread;
static pthread_mutex_t  audio_lock = PTHREAD_MUTEX_INITIALIZER;
static gint             running = 0;
static gint             available = 0;
static float            master_volume = 0.8f;
static Voice            voices[MAX_VOICES];
static float            sine_table[TABLE_SIZE + 1];

#define RELEASE_COEF (expf(-1.0f / (0.085f * SAMPLE_RATE)))

/* ------------------------------------------------------------------ */
/* Tabla de seno                                                        */
/* ------------------------------------------------------------------ */

static void init_sine_table(void)
{
    int i;
    for (i = 0; i <= TABLE_SIZE; i++)
        sine_table[i] = sinf((float)(2.0 * G_PI * i / TABLE_SIZE));
}

static inline float sine_lookup(double phase)
{
    double pos = phase * TABLE_SIZE;
    int index = (int)pos;
    float frac = (float)(pos - index);

    if (index < 0)
        index = 0;
    else if (index >= TABLE_SIZE)
        index = TABLE_SIZE - 1;

    return sine_table[index] +
           (sine_table[index + 1] - sine_table[index]) * frac;
}

/* ------------------------------------------------------------------ */
/* Voces                                                                */
/* ------------------------------------------------------------------ */

static void voice_start(Voice *voice, int note, float velocity)
{
    static const float amplitudes[PARTIALS] = { 1.0f, 0.48f, 0.22f, 0.10f };
    double frequency = 440.0 * pow(2.0, (note - 69) / 12.0);
    double t;
    double tau;
    int p;

    voice->active = 1;
    voice->releasing = 0;
    voice->attacking = 1;
    voice->note = note;
    voice->velocity = velocity;
    voice->amp = 0.0f;
    voice->attack_step = velocity / (0.006f * SAMPLE_RATE);

    /* Las notas graves resuenan mas tiempo que las agudas. */
    t = (note - 21) / 87.0;
    tau = 2.6 - 1.9 * t;
    if (tau < 0.45)
        tau = 0.45;
    voice->decay = expf(-1.0f / (float)(tau * SAMPLE_RATE));

    for (p = 0; p < PARTIALS; p++) {
        double partial_freq = frequency * (p + 1) * (1.0 + 0.0006 * p * p);
        voice->partial_amp[p] = amplitudes[p];
        if (partial_freq > SAMPLE_RATE * 0.45) {
            voice->partial_amp[p] = 0.0f;
            voice->phase_inc[p] = 0.0;
            voice->phase[p] = 0.0;
        } else {
            voice->phase_inc[p] = partial_freq / SAMPLE_RATE;
            /* Fase inicial distinta por nota: ataque menos "digital". */
            voice->phase[p] = fmod((note * 0.137 + p * 0.211), 1.0);
        }
    }
}

static void note_on_locked(int note, float velocity)
{
    Voice *voice = NULL;
    int i;

    if (velocity < 0.05f)
        velocity = 0.05f;
    if (velocity > 1.0f)
        velocity = 1.0f;

    /* Reutiliza una voz de la misma nota para evitar duplicados. */
    for (i = 0; i < MAX_VOICES; i++) {
        if (voices[i].active && voices[i].note == note && !voices[i].releasing) {
            voice = &voices[i];
            break;
        }
    }

    if (voice == NULL) {
        for (i = 0; i < MAX_VOICES; i++) {
            if (!voices[i].active) {
                voice = &voices[i];
                break;
            }
        }
    }

    if (voice == NULL) {
        float quietest = 2.0f;
        for (i = 0; i < MAX_VOICES; i++) {
            if (voices[i].amp < quietest) {
                quietest = voices[i].amp;
                voice = &voices[i];
            }
        }
    }

    if (voice != NULL)
        voice_start(voice, note, velocity);
}

static void note_off_locked(int note)
{
    int i;
    for (i = 0; i < MAX_VOICES; i++) {
        if (voices[i].active && voices[i].note == note && !voices[i].releasing) {
            voices[i].releasing = 1;
            voices[i].attacking = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Mezcla                                                               */
/* ------------------------------------------------------------------ */

static void render_frames(int16_t *out, int frames)
{
    int i, v, p;

    for (i = 0; i < frames; i++) {
        float mix = 0.0f;

        for (v = 0; v < MAX_VOICES; v++) {
            Voice *voice = &voices[v];
            float sample = 0.0f;

            if (!voice->active)
                continue;

            for (p = 0; p < PARTIALS; p++) {
                if (voice->partial_amp[p] == 0.0f)
                    continue;
                sample += sine_lookup(voice->phase[p]) * voice->partial_amp[p];
                voice->phase[p] += voice->phase_inc[p];
                if (voice->phase[p] >= 1.0)
                    voice->phase[p] -= 1.0;
            }

            if (voice->releasing) {
                voice->amp *= RELEASE_COEF;
            } else if (voice->attacking) {
                voice->amp += voice->attack_step;
                if (voice->amp >= voice->velocity) {
                    voice->amp = voice->velocity;
                    voice->attacking = 0;
                }
            } else {
                voice->amp *= voice->decay;
            }

            if (voice->amp < 0.0006f) {
                voice->active = 0;
                voice->amp = 0.0f;
                continue;
            }

            mix += sample * voice->amp;
        }

        mix = tanhf(mix * master_volume * 0.40f);
        out[i * 2] = out[i * 2 + 1] = (int16_t)(mix * 32767.0f);
    }
}

/* ------------------------------------------------------------------ */
/* Hilo de audio                                                       */
/* ------------------------------------------------------------------ */

static void *audio_loop(void *data)
{
    int16_t buffer[PERIOD_FRAMES * CHANNELS];
    (void)data;

    while (g_atomic_int_get(&running)) {
        int16_t *ptr = buffer;
        int remaining = PERIOD_FRAMES;

        pthread_mutex_lock(&audio_lock);
        render_frames(buffer, PERIOD_FRAMES);
        pthread_mutex_unlock(&audio_lock);

        while (remaining > 0 && g_atomic_int_get(&running)) {
            snd_pcm_sframes_t written = snd_pcm_writei(pcm, ptr, remaining);

            if (written == -EAGAIN) {
                snd_pcm_wait(pcm, 100);
                continue;
            }
            if (written < 0) {
                if (snd_pcm_recover(pcm, (int)written, 1) < 0) {
                    g_usleep(20000);
                    break;
                }
                continue;
            }
            ptr += written * CHANNELS;
            remaining -= (int)written;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* API publica                                                          */
/* ------------------------------------------------------------------ */

gboolean audio_init(void)
{
    int rc;

    init_sine_table();

    rc = snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0);
    if (rc < 0) {
        g_printerr("Audio: no se pudo abrir el dispositivo ALSA (%s). "
                   "Se usara el modo silencioso.\n", snd_strerror(rc));
        pcm = NULL;
        return FALSE;
    }

    rc = snd_pcm_set_params(pcm,
                            SND_PCM_FORMAT_S16_LE,
                            SND_PCM_ACCESS_RW_INTERLEAVED,
                            CHANNELS,
                            SAMPLE_RATE,
                            1,      /* permitir remuestreo */
                            60000); /* latencia en microsegundos */
    if (rc < 0) {
        g_printerr("Audio: no se pudieron configurar los parametros PCM (%s).\n",
                   snd_strerror(rc));
        snd_pcm_close(pcm);
        pcm = NULL;
        return FALSE;
    }

    g_atomic_int_set(&running, 1);
    if (pthread_create(&audio_thread, NULL, audio_loop, NULL) != 0) {
        g_printerr("Audio: no se pudo crear el hilo de audio.\n");
        g_atomic_int_set(&running, 0);
        snd_pcm_close(pcm);
        pcm = NULL;
        return FALSE;
    }

    g_atomic_int_set(&available, 1);
    return TRUE;
}

void audio_shutdown(void)
{
    if (!g_atomic_int_get(&available))
        return;

    g_atomic_int_set(&running, 0);
    if (pcm != NULL)
        snd_pcm_drop(pcm);
    pthread_join(audio_thread, NULL);
    if (pcm != NULL) {
        snd_pcm_close(pcm);
        pcm = NULL;
    }
    memset(voices, 0, sizeof(voices));
    g_atomic_int_set(&available, 0);
}

gboolean audio_available(void)
{
    return g_atomic_int_get(&available) != 0;
}

void audio_note_on(int midi_note, float velocity)
{
    if (!g_atomic_int_get(&available) || midi_note < 0 || midi_note > 127)
        return;
    pthread_mutex_lock(&audio_lock);
    note_on_locked(midi_note, velocity);
    pthread_mutex_unlock(&audio_lock);
}

void audio_note_off(int midi_note)
{
    if (!g_atomic_int_get(&available))
        return;
    pthread_mutex_lock(&audio_lock);
    note_off_locked(midi_note);
    pthread_mutex_unlock(&audio_lock);
}

void audio_all_off(void)
{
    int i;

    if (!g_atomic_int_get(&available))
        return;
    pthread_mutex_lock(&audio_lock);
    for (i = 0; i < MAX_VOICES; i++) {
        if (voices[i].active) {
            voices[i].releasing = 1;
            voices[i].attacking = 0;
        }
    }
    pthread_mutex_unlock(&audio_lock);
}

void audio_set_volume(float volume)
{
    pthread_mutex_lock(&audio_lock);
    master_volume = CLAMP(volume, 0.0f, 1.0f);
    pthread_mutex_unlock(&audio_lock);
}

float audio_get_volume(void)
{
    float volume;

    pthread_mutex_lock(&audio_lock);
    volume = master_volume;
    pthread_mutex_unlock(&audio_lock);
    return volume;
}
