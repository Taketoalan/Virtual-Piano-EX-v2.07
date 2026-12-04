/*
 * Virtual Piano EX v2.07
 * Teclado de piano dibujado con Cairo dentro de un GtkDrawingArea.
 */
#ifndef PIANO_H
#define PIANO_H

#include <gtk/gtk.h>

#include "keymap.h"

G_BEGIN_DECLS

#define PIANO_TYPE (piano_get_type())
G_DECLARE_FINAL_TYPE(Piano, piano, PIANO, PIANO, GtkDrawingArea)

/* G_DECLARE_FINAL_TYPE genera PIANO_PIANO(); usamos un alias corto. */
#ifndef PIANO
#define PIANO(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), PIANO_TYPE, Piano))
#endif

/* Crea el widget. El KeyMap debe seguir vivo mientras lo use el piano. */
GtkWidget *piano_new(KeyMap *keymap);
void       piano_set_keymap(Piano *piano, KeyMap *keymap);

/* Resalta (o no) una nota en el dibujo. */
void piano_set_active(Piano *piano, int midi_note, gboolean active);

/* Cancela una pulsacion de raton en curso (por ejemplo al perder foco). */
void piano_cancel_mouse(Piano *piano);

G_END_DECLS

#endif /* PIANO_H */
