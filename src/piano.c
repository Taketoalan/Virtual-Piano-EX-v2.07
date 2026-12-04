#include "piano.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <string.h>

#define KEY_MARGIN  8.0
#define MAX_WHITE   48
#define MAX_BLACK   48

struct _Piano {
    GtkDrawingArea parent_instance;

    KeyMap  *keymap;
    gboolean active[128];
    int      mouse_note;

    /* Cache del ultimo reparto de teclas (para dibujar y pulsar). */
    int    n_white;
    int    white_midi[MAX_WHITE];
    double white_x[MAX_WHITE];
    double white_w;
    double key_top;
    double key_h;

    int    n_black;
    int    black_midi[MAX_BLACK];
    double black_x[MAX_BLACK];
    double black_w;
    double black_h;
};

G_DEFINE_TYPE(Piano, piano, GTK_TYPE_DRAWING_AREA)

enum {
    SIGNAL_NOTE_ON,
    SIGNAL_NOTE_OFF,
    N_SIGNALS
};

static guint signals[N_SIGNALS];

/* ------------------------------------------------------------------ */
/* Utilidades de dibujo                                                */
/* ------------------------------------------------------------------ */

static gboolean is_black_note(int midi_note)
{
    switch (midi_note % 12) {
    case 1: case 3: case 6: case 8: case 10:
        return TRUE;
    default:
        return FALSE;
    }
}

static void rounded_rect(cairo_t *cr, double x, double y,
                         double width, double height, double radius)
{
    double r = MIN(radius, MIN(width, height) / 2.0);

    cairo_new_sub_path(cr);
    cairo_arc(cr, x + width - r, y + r, r, -G_PI_2, 0);
    cairo_arc(cr, x + width - r, y + height - r, r, 0, G_PI_2);
    cairo_arc(cr, x + r, y + height - r, r, G_PI_2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 1.5 * G_PI);
    cairo_close_path(cr);
}

static void set_font(cairo_t *cr, double size, gboolean bold)
{
    cairo_select_font_face(cr, "Sans",
                           CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD
                                : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
}

static void centered_text(cairo_t *cr, double cx, double cy, const char *text)
{
    cairo_text_extents_t extents;

    cairo_text_extents(cr, text, &extents);
    cairo_move_to(cr,
                  cx - extents.width / 2.0 - extents.x_bearing,
                  cy - extents.height / 2.0 - extents.y_bearing);
    cairo_show_text(cr, text);
}

static void compute_layout(Piano *self, int width, int height)
{
    int first, last, midi, i;
    double total_width;

    if (self->keymap == NULL) {
        self->n_white = 0;
        self->n_black = 0;
        return;
    }

    keymap_visible_range(self->keymap, &first, &last);

    self->n_white = 0;
    for (midi = first; midi <= last && self->n_white < MAX_WHITE; midi++) {
        if (!is_black_note(midi)) {
            self->white_midi[self->n_white] = midi;
            self->n_white++;
        }
    }

    self->white_w = 1.0;
    self->key_top = KEY_MARGIN;
    self->key_h = MAX(1.0, height - 2.0 * KEY_MARGIN);
    total_width = MAX(1.0, width - 2.0 * KEY_MARGIN);
    if (self->n_white > 0)
        self->white_w = total_width / self->n_white;

    for (i = 0; i < self->n_white; i++)
        self->white_x[i] = KEY_MARGIN + i * self->white_w;

    self->n_black = 0;
    self->black_w = self->white_w * 0.62;
    self->black_h = self->key_h * 0.62;

    for (midi = first; midi <= last && self->n_black < MAX_BLACK; midi++) {
        int previous_white = -1;
        double center;

        if (!is_black_note(midi))
            continue;

        for (i = 0; i < self->n_white; i++) {
            if (self->white_midi[i] < midi)
                previous_white = i;
            else
                break;
        }
        if (previous_white < 0)
            continue;

        center = self->white_x[previous_white] + self->white_w;
        self->black_midi[self->n_black] = midi;
        self->black_x[self->n_black] = center - self->black_w / 2.0;
        self->n_black++;
    }
}

/* ------------------------------------------------------------------ */
/* Dibujo                                                               */
/* ------------------------------------------------------------------ */

static void draw_white_key(Piano *self, cairo_t *cr, int index,
                           gboolean pressed)
{
    int midi = self->white_midi[index];
    double x = self->white_x[index];
    double y = self->key_top;
    double w = self->white_w;
    double h = self->key_h;
    cairo_pattern_t *pattern;
    guint key;
    double font_size;

    pattern = cairo_pattern_create_linear(0, y, 0, y + h);
    if (pressed) {
        cairo_pattern_add_color_stop_rgb(pattern, 0.0, 1.00, 0.84, 0.47);
        cairo_pattern_add_color_stop_rgb(pattern, 1.0, 0.95, 0.61, 0.17);
    } else {
        cairo_pattern_add_color_stop_rgb(pattern, 0.0, 0.995, 0.995, 0.985);
        cairo_pattern_add_color_stop_rgb(pattern, 1.0, 0.865, 0.865, 0.885);
    }

    rounded_rect(cr, x + 0.5, y, w - 1.0, h - 0.5, 4.0);
    cairo_set_source(cr, pattern);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pattern);

    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 0.05, 0.05, 0.07, 0.75);
    cairo_stroke(cr);

    /* Brillo superior de la tecla. */
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, pressed ? 0.25 : 0.6);
    cairo_rectangle(cr, x + 3.0, y + 2.0, MAX(1.0, w - 6.0), 2.0);
    cairo_fill(cr);

    if (w < 20.0)
        return;

    cairo_save(cr);
    cairo_rectangle(cr, x + 1.0, y, w - 2.0, h);
    cairo_clip(cr);

    key = keymap_get_key(self->keymap, midi);
    font_size = (w >= 42.0) ? 11.0 : (w >= 30.0 ? 10.0 : 9.0);

    if (key != 0) {
        const char *key_name = keymap_key_name(key);
        cairo_text_extents_t extents;
        double badge_h = 18.0;
        double badge_w;
        double badge_x;
        double badge_y;

        set_font(cr, font_size, TRUE);
        cairo_text_extents(cr, key_name, &extents);
        badge_w = MIN(extents.width + 12.0, w - 8.0);
        badge_x = x + (w - badge_w) / 2.0;
        badge_y = y + h - badge_h - 17.0;

        rounded_rect(cr, badge_x, badge_y, badge_w, badge_h, 5.0);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, pressed ? 0.18 : 0.09);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.18);
        cairo_stroke(cr);

        cairo_set_source_rgb(cr, pressed ? 0.20 : 0.16,
                             pressed ? 0.12 : 0.16,
                             pressed ? 0.02 : 0.19);
        centered_text(cr, x + w / 2.0, badge_y + badge_h / 2.0, key_name);
    }

    if (w >= 26.0) {
        const char *note_name = keymap_note_name(midi);
        set_font(cr, 9.0, FALSE);
        cairo_set_source_rgba(cr, 0.20, 0.20, 0.24, pressed ? 0.9 : 0.65);
        cairo_move_to(cr, x + 4.0, y + h - 5.5);
        cairo_show_text(cr, note_name);
    }

    cairo_restore(cr);
}

static void draw_black_key(Piano *self, cairo_t *cr, int index,
                           gboolean pressed)
{
    int midi = self->black_midi[index];
    double x = self->black_x[index];
    double y = self->key_top;
    double w = self->black_w;
    double h = self->black_h;
    cairo_pattern_t *pattern;
    guint key;

    /* Sombra sobre las teclas blancas. */
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.30);
    rounded_rect(cr, x + 2.0, y + 3.0, w, h, 3.0);
    cairo_fill(cr);

    pattern = cairo_pattern_create_linear(0, y, 0, y + h);
    if (pressed) {
        cairo_pattern_add_color_stop_rgb(pattern, 0.0, 0.98, 0.70, 0.30);
        cairo_pattern_add_color_stop_rgb(pattern, 1.0, 0.76, 0.42, 0.06);
    } else {
        cairo_pattern_add_color_stop_rgb(pattern, 0.0, 0.21, 0.21, 0.25);
        cairo_pattern_add_color_stop_rgb(pattern, 1.0, 0.055, 0.055, 0.075);
    }

    rounded_rect(cr, x, y, w, h, 3.0);
    cairo_set_source(cr, pattern);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pattern);

    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.9);
    cairo_stroke(cr);

    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, pressed ? 0.35 : 0.16);
    cairo_rectangle(cr, x + 2.0, y + 2.0, MAX(1.0, w - 4.0), 1.5);
    cairo_fill(cr);

    key = keymap_get_key(self->keymap, midi);
    if (key != 0 && w >= 13.0 && h >= 30.0) {
        const char *key_name = keymap_key_name(key);
        cairo_save(cr);
        cairo_rectangle(cr, x, y, w, h);
        cairo_clip(cr);
        set_font(cr, (w >= 24.0) ? 10.0 : 8.5, TRUE);
        cairo_set_source_rgba(cr, pressed ? 0.16 : 0.90,
                             pressed ? 0.09 : 0.90,
                             pressed ? 0.02 : 0.95,
                             pressed ? 0.95 : 0.85);
        centered_text(cr, x + w / 2.0, y + h - 9.0, key_name);
        cairo_restore(cr);
    }
}

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    Piano *self = PIANO(widget);
    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);
    cairo_pattern_t *background;
    int i;

    (void)data;

    background = cairo_pattern_create_linear(0, 0, 0, height);
    cairo_pattern_add_color_stop_rgb(background, 0.0, 0.085, 0.090, 0.115);
    cairo_pattern_add_color_stop_rgb(background, 1.0, 0.035, 0.038, 0.050);
    cairo_set_source(cr, background);
    cairo_paint(cr);
    cairo_pattern_destroy(background);

    if (self->keymap == NULL || width < 20 || height < 20)
        return FALSE;

    compute_layout(self, width, height);

    /* Fieltro superior. */
    cairo_set_source_rgba(cr, 0.34, 0.11, 0.14, 0.95);
    cairo_rectangle(cr, KEY_MARGIN, MAX(0.0, self->key_top - 4.0),
                    MAX(0.0, width - 2.0 * KEY_MARGIN), 2.0);
    cairo_fill(cr);

    for (i = 0; i < self->n_white; i++)
        draw_white_key(self, cr, i, self->active[self->white_midi[i]]);

    for (i = 0; i < self->n_black; i++)
        draw_black_key(self, cr, i, self->active[self->black_midi[i]]);

    return FALSE;
}

/* ------------------------------------------------------------------ */
/* Raton                                                                */
/* ------------------------------------------------------------------ */

static int hit_test(Piano *self, double x, double y)
{
    int width = gtk_widget_get_allocated_width(GTK_WIDGET(self));
    int height = gtk_widget_get_allocated_height(GTK_WIDGET(self));
    int i;

    if (self->keymap == NULL)
        return -1;

    compute_layout(self, width, height);

    if (self->n_white == 0)
        return -1;
    if (x < KEY_MARGIN || x > width - KEY_MARGIN ||
        y < self->key_top || y > self->key_top + self->key_h)
        return -1;

    if (y <= self->key_top + self->black_h) {
        for (i = 0; i < self->n_black; i++) {
            if (x >= self->black_x[i] && x <= self->black_x[i] + self->black_w)
                return self->black_midi[i];
        }
    }

    i = (int)((x - KEY_MARGIN) / self->white_w);
    i = CLAMP(i, 0, self->n_white - 1);
    return self->white_midi[i];
}

static gboolean on_button_press(GtkWidget *widget, GdkEventButton *event,
                                gpointer data)
{
    Piano *self = PIANO(widget);
    int note;
    float velocity;

    (void)data;

    if (event->button != 1)
        return FALSE;

    gtk_widget_grab_focus(widget);
    note = hit_test(self, event->x, event->y);
    if (note < 0)
        return FALSE;

    self->mouse_note = note;
    velocity = (float)CLAMP(
        0.45 + 0.55 * ((event->y - self->key_top) / MAX(1.0, self->key_h)),
        0.45, 1.0);
    g_signal_emit(widget, signals[SIGNAL_NOTE_ON], 0, note, velocity);
    return TRUE;
}

static gboolean on_button_release(GtkWidget *widget, GdkEventButton *event,
                                  gpointer data)
{
    Piano *self = PIANO(widget);

    (void)event;
    (void)data;

    if (self->mouse_note >= 0) {
        int note = self->mouse_note;
        self->mouse_note = -1;
        g_signal_emit(widget, signals[SIGNAL_NOTE_OFF], 0, note);
    }
    return TRUE;
}

static gboolean on_motion(GtkWidget *widget, GdkEventMotion *event,
                          gpointer data)
{
    Piano *self = PIANO(widget);
    int note;

    (void)data;

    if (self->mouse_note < 0)
        return FALSE;

    note = hit_test(self, event->x, event->y);
    if (note != self->mouse_note) {
        int old_note = self->mouse_note;
        self->mouse_note = note;
        if (old_note >= 0)
            g_signal_emit(widget, signals[SIGNAL_NOTE_OFF], 0, old_note);
        if (note >= 0)
            g_signal_emit(widget, signals[SIGNAL_NOTE_ON], 0, note, 0.8);
    }
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* API publica                                                          */
/* ------------------------------------------------------------------ */

void piano_set_keymap(Piano *self, KeyMap *keymap)
{
    g_return_if_fail(PIANO_IS_PIANO(self));
    self->keymap = keymap;
    gtk_widget_queue_draw(GTK_WIDGET(self));
}

GtkWidget *piano_new(KeyMap *keymap)
{
    Piano *self = g_object_new(PIANO_TYPE, NULL);
    self->keymap = keymap;
    return GTK_WIDGET(self);
}

void piano_set_active(Piano *self, int midi_note, gboolean active)
{
    g_return_if_fail(PIANO_IS_PIANO(self));

    if (midi_note < 0 || midi_note > 127)
        return;
    if (self->active[midi_note] != active) {
        self->active[midi_note] = active;
        gtk_widget_queue_draw(GTK_WIDGET(self));
    }
}

void piano_cancel_mouse(Piano *self)
{
    g_return_if_fail(PIANO_IS_PIANO(self));

    if (self->mouse_note >= 0) {
        int note = self->mouse_note;
        self->mouse_note = -1;
        g_signal_emit(GTK_WIDGET(self), signals[SIGNAL_NOTE_OFF], 0, note);
    }
}

/* ------------------------------------------------------------------ */
/* Inicializacion                                                       */
/* ------------------------------------------------------------------ */

static void piano_init(Piano *self)
{
    GtkWidget *widget = GTK_WIDGET(self);

    self->keymap = NULL;
    self->mouse_note = -1;
    memset(self->active, 0, sizeof(self->active));

    gtk_widget_set_can_focus(widget, TRUE);
    gtk_widget_set_hexpand(widget, TRUE);
    gtk_widget_set_vexpand(widget, TRUE);
    gtk_widget_add_events(widget,
                          GDK_BUTTON_PRESS_MASK |
                          GDK_BUTTON_RELEASE_MASK |
                          GDK_POINTER_MOTION_MASK);

    g_signal_connect(widget, "draw", G_CALLBACK(on_draw), NULL);
    g_signal_connect(widget, "button-press-event",
                     G_CALLBACK(on_button_press), NULL);
    g_signal_connect(widget, "button-release-event",
                     G_CALLBACK(on_button_release), NULL);
    g_signal_connect(widget, "motion-notify-event",
                     G_CALLBACK(on_motion), NULL);
}

static void piano_class_init(PianoClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);

    (void)object_class;

    signals[SIGNAL_NOTE_ON] = g_signal_new(
        "note-on", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, g_cclosure_marshal_generic,
        G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_DOUBLE);

    signals[SIGNAL_NOTE_OFF] = g_signal_new(
        "note-off", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, g_cclosure_marshal_generic,
        G_TYPE_NONE, 1, G_TYPE_INT);
}
