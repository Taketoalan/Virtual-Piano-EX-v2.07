/*
 * Virtual Piano EX v2.07
 * Mapa de teclas: relaciona cada nota MIDI (A0..C8) con una tecla del
 * teclado del ordenador y guarda los ajustes de vista y volumen.
 */
#ifndef KEYMAP_H
#define KEYMAP_H

#include <glib.h>

#define KEYMAP_NOTE_MIN 21   /* A0  */
#define KEYMAP_NOTE_MAX 108  /* C8  */
#define KEYMAP_NOTE_COUNT (KEYMAP_NOTE_MAX - KEYMAP_NOTE_MIN + 1)

typedef struct {
    guint  keys[KEYMAP_NOTE_COUNT]; /* keyval de GDK, 0 = sin asignar */
    int    base_octave;             /* primera octava visible           */
    int    visible_octaves;         /* numero de octavas dibujadas      */
    double volume;                  /* 0.0 .. 1.0                       */
} KeyMap;

/* Valores por defecto (mapeo clasico de dos filas, C3..E5). */
void keymap_init_defaults(KeyMap *km);

/* Borra todas las teclas y vuelve a aplicar el mapeo por defecto,
 * conservando los ajustes de vista y volumen. */
void keymap_reset_keys(KeyMap *km);

/* Asigna una tecla a una nota. Si la tecla ya estaba asignada a otra
 * nota, se elimina de esa otra nota para evitar duplicados. */
void keymap_set_key(KeyMap *km, int midi_note, guint keyval);

/* Tecla asignada a una nota (0 si no tiene). */
guint keymap_get_key(const KeyMap *km, int midi_note);

/* Nota asociada a una tecla, o -1 si no hay ninguna. */
int keymap_note_for_key(const KeyMap *km, guint keyval);

/* Rango visible calculado a partir de base_octave/visible_octaves. */
void keymap_visible_range(const KeyMap *km, int *first_midi, int *last_midi);

/* Mayor octava inicial permitida con el numero de octavas visibles. */
int keymap_max_base_octave(const KeyMap *km);

/* Ruta del archivo de configuracion
 * (~/.config/virtual-piano-ex/keymap.conf o $VPEX_CONFIG). */
char *keymap_default_path(void);

gboolean keymap_load(KeyMap *km, const char *path, GError **error);
gboolean keymap_save(const KeyMap *km, const char *path, GError **error);

/* Nombres de nota, por ejemplo "C#4" y "Do#4".
 * Devuelven punteros a buffers internos rotativos: copiar si se van a
 * conservar o si se necesitan mas de ocho resultados a la vez. */
const char *keymap_note_name(int midi_note);
const char *keymap_note_name_es(int midi_note);

/* Texto legible de una tecla ("A", "Espacio", ",", "F5"...). */
const char *keymap_key_name(guint keyval);

#endif /* KEYMAP_H */
