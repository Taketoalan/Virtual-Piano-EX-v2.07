#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "keymap.h"
#include "piano.h"

#define APP_TITLE "Virtual Piano EX v2.07"

typedef struct {
    GtkApplication *application;
    GtkWidget *window;
    GtkWidget *piano;
    GtkWidget *status_label;
    GtkWidget *range_label;
    GtkWidget *prev_button;
    GtkWidget *next_button;
    GtkWidget *volume_scale;
    GtkWidget *sustain_button;

    KeyMap keymap;
    int holds[128];
    gboolean sustained[128];
    gboolean sustain;

    GHashTable *pressed_keys; /* keyval -> midi + 1 */
    char *config_path;
} App;

/* ------------------------------------------------------------------ */
/* Teclas                                                               */
/* ------------------------------------------------------------------ */

/* Convierte mayusculas y simbolos con Shift a la tecla "base", para que
 * Shift+2 siga tocando el mismo piano que 2. */
static guint normalize_keyval(guint keyval)
{
    switch (keyval) {
    case GDK_KEY_exclam:        return GDK_KEY_1;
    case GDK_KEY_at:            return GDK_KEY_2;
    case GDK_KEY_numbersign:    return GDK_KEY_3;
    case GDK_KEY_dollar:        return GDK_KEY_4;
    case GDK_KEY_percent:       return GDK_KEY_5;
    case GDK_KEY_asciicircum:   return GDK_KEY_6;
    case GDK_KEY_ampersand:     return GDK_KEY_7;
    case GDK_KEY_asterisk:      return GDK_KEY_8;
    case GDK_KEY_parenleft:     return GDK_KEY_9;
    case GDK_KEY_parenright:    return GDK_KEY_0;
    case GDK_KEY_less:          return GDK_KEY_comma;
    case GDK_KEY_greater:       return GDK_KEY_period;
    case GDK_KEY_question:      return GDK_KEY_slash;
    case GDK_KEY_colon:         return GDK_KEY_semicolon;
    case GDK_KEY_quotedbl:      return GDK_KEY_apostrophe;
    case GDK_KEY_underscore:    return GDK_KEY_minus;
    case GDK_KEY_plus:          return GDK_KEY_equal;
    case GDK_KEY_braceleft:     return GDK_KEY_bracketleft;
    case GDK_KEY_braceright:    return GDK_KEY_bracketright;
    case GDK_KEY_bar:           return GDK_KEY_backslash;
    case GDK_KEY_asciitilde:    return GDK_KEY_grave;
    default:
        if (keyval >= GDK_KEY_A && keyval <= GDK_KEY_Z)
            return keyval + (GDK_KEY_a - GDK_KEY_A);
        return gdk_keyval_to_lower(keyval);
    }
}

/* ------------------------------------------------------------------ */
/* Estado de las notas                                                  */
/* ------------------------------------------------------------------ */

static void show_note_status(App *app, int midi_note)
{
    guint key;
    char *message;

    key = keymap_get_key(&app->keymap, midi_note);
    if (key != 0) {
        message = g_strdup_printf("%s (%s)  ·  tecla %s",
                                  keymap_note_name_es(midi_note),
                                  keymap_note_name(midi_note),
                                  keymap_key_name(key));
    } else {
        message = g_strdup_printf("%s (%s)  ·  sin tecla asignada",
                                  keymap_note_name_es(midi_note),
                                  keymap_note_name(midi_note));
    }

    if (app->status_label != NULL)
        gtk_label_set_text(GTK_LABEL(app->status_label), message);
    g_free(message);
}

static void app_note_on(App *app, int midi_note, double velocity)
{
    if (midi_note < 0 || midi_note > 127)
        return;

    if (app->holds[midi_note]++ == 0) {
        app->sustained[midi_note] = FALSE;
        audio_note_on(midi_note, (float)velocity);
        if (app->piano != NULL)
            piano_set_active(PIANO(app->piano), midi_note, TRUE);
    }
    show_note_status(app, midi_note);
}

static void app_note_off(App *app, int midi_note)
{
    if (midi_note < 0 || midi_note > 127)
        return;
    if (app->holds[midi_note] <= 0)
        return;

    if (--app->holds[midi_note] == 0) {
        if (app->sustain) {
            app->sustained[midi_note] = TRUE;
        } else {
            audio_note_off(midi_note);
            if (app->piano != NULL)
                piano_set_active(PIANO(app->piano), midi_note, FALSE);
        }
    }
}

static void app_panic(App *app)
{
    int note;

    memset(app->holds, 0, sizeof(app->holds));
    memset(app->sustained, 0, sizeof(app->sustained));
    audio_all_off();
    if (app->piano != NULL) {
        for (note = KEYMAP_NOTE_MIN; note <= KEYMAP_NOTE_MAX; note++)
            piano_set_active(PIANO(app->piano), note, FALSE);
    }
    if (app->pressed_keys != NULL)
        g_hash_table_remove_all(app->pressed_keys);
}

static void on_piano_note_on(GtkWidget *widget, int midi_note,
                             double velocity, gpointer data)
{
    (void)widget;
    app_note_on((App *)data, midi_note, velocity);
}

static void on_piano_note_off(GtkWidget *widget, int midi_note,
                              gpointer data)
{
    (void)widget;
    app_note_off((App *)data, midi_note);
}

/* ------------------------------------------------------------------ */
/* Vista, guardado y controles                                          */
/* ------------------------------------------------------------------ */

static void app_save(App *app)
{
    GError *error = NULL;

    if (app->config_path == NULL)
        return;

    if (!keymap_save(&app->keymap, app->config_path, &error)) {
        g_warning("No se pudo guardar la configuracion: %s",
                  error != NULL ? error->message : "error desconocido");
        g_clear_error(&error);
    }
}

static void update_view(App *app)
{
    int first, last;
    int max_base;
    char *first_name;
    char *last_name;
    char *text;

    max_base = keymap_max_base_octave(&app->keymap);
    app->keymap.base_octave = CLAMP(app->keymap.base_octave, 0, max_base);
    keymap_visible_range(&app->keymap, &first, &last);

    first_name = g_strdup(keymap_note_name(first));
    last_name = g_strdup(keymap_note_name(last));
    text = g_strdup_printf("%s – %s", first_name, last_name);
    g_free(first_name);
    g_free(last_name);

    if (app->range_label != NULL)
        gtk_label_set_text(GTK_LABEL(app->range_label), text);
    g_free(text);

    if (app->prev_button != NULL)
        gtk_widget_set_sensitive(app->prev_button,
                                 app->keymap.base_octave > 0);
    if (app->next_button != NULL)
        gtk_widget_set_sensitive(app->next_button,
                                 app->keymap.base_octave < max_base);
    if (app->piano != NULL)
        gtk_widget_queue_draw(app->piano);
}

static void shift_octave(App *app, int delta)
{
    int old_octave = app->keymap.base_octave;
    int new_octave = CLAMP(old_octave + delta, 0,
                           keymap_max_base_octave(&app->keymap));

    if (new_octave == old_octave)
        return;

    app->keymap.base_octave = new_octave;
    update_view(app);
    app_save(app);

    if (app->piano != NULL)
        gtk_widget_grab_focus(app->piano);
}

static void on_prev_clicked(GtkButton *button, gpointer data)
{
    (void)button;
    shift_octave((App *)data, -1);
}

static void on_next_clicked(GtkButton *button, gpointer data)
{
    (void)button;
    shift_octave((App *)data, 1);
}

static void on_sustain_toggled(GtkToggleButton *button, gpointer data)
{
    App *app = data;
    int note;

    app->sustain = gtk_toggle_button_get_active(button);

    if (!app->sustain) {
        for (note = KEYMAP_NOTE_MIN; note <= KEYMAP_NOTE_MAX; note++) {
            if (app->sustained[note]) {
                app->sustained[note] = FALSE;
                audio_note_off(note);
                if (app->piano != NULL)
                    piano_set_active(PIANO(app->piano), note, FALSE);
            }
        }
    }

    if (app->piano != NULL)
        gtk_widget_grab_focus(app->piano);
}

static void on_volume_changed(GtkRange *range, gpointer data)
{
    App *app = data;
    double value = gtk_range_get_value(range) / 100.0;
    char *tooltip;

    app->keymap.volume = CLAMP(value, 0.0, 1.0);
    audio_set_volume((float)app->keymap.volume);

    tooltip = g_strdup_printf("Volumen: %d %%",
                              (int)(app->keymap.volume * 100.0 + 0.5));
    gtk_widget_set_tooltip_text(GTK_WIDGET(range), tooltip);
    g_free(tooltip);
}

/* ------------------------------------------------------------------ */
/* Dialogo de configuracion                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    App *app;
    GtkWidget *dialog;
    KeyMap work;
    GtkWidget *key_buttons[KEYMAP_NOTE_COUNT];
    GtkWidget *clear_buttons[KEYMAP_NOTE_COUNT];
    GtkWidget *octaves_spin;
} Settings;

typedef struct {
    Settings *settings;
    GtkWidget *dialog;
    int midi_note;
} Capture;

static void settings_refresh(Settings *settings)
{
    int i;

    for (i = 0; i < KEYMAP_NOTE_COUNT; i++) {
        guint key = settings->work.keys[i];
        const char *label = (key != 0) ? keymap_key_name(key) : "Sin asignar";

        if (settings->key_buttons[i] != NULL)
            gtk_button_set_label(GTK_BUTTON(settings->key_buttons[i]), label);
        if (settings->clear_buttons[i] != NULL)
            gtk_widget_set_sensitive(settings->clear_buttons[i], key != 0);
    }
}

static gboolean capture_key_press(GtkWidget *widget, GdkEventKey *event,
                                  gpointer data)
{
    Capture *capture = data;
    guint keyval;

    (void)widget;

    if (event->keyval == GDK_KEY_Escape) {
        gtk_widget_destroy(capture->dialog);
        return TRUE;
    }

    if (event->is_modifier)
        return TRUE;

    keyval = normalize_keyval(event->keyval);
    if (keyval == 0 || keyval == GDK_KEY_Escape)
        return TRUE;

    keymap_set_key(&capture->settings->work, capture->midi_note, keyval);
    settings_refresh(capture->settings);
    gtk_widget_destroy(capture->dialog);
    return TRUE;
}

static void begin_capture(Settings *settings, int midi_note)
{
    GtkWidget *dialog;
    GtkWidget *content;
    GtkWidget *catcher;
    GtkWidget *box;
    GtkWidget *title;
    GtkWidget *hint;
    Capture *capture;
    char *markup;

    dialog = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Asignar tecla");
    gtk_window_set_transient_for(GTK_WINDOW(dialog),
                                 GTK_WINDOW(settings->dialog));
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 420, 200);

    content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));

    catcher = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(catcher), FALSE);
    gtk_widget_set_can_focus(catcher, TRUE);
    gtk_widget_add_events(catcher, GDK_KEY_PRESS_MASK);

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 24);
    gtk_widget_set_margin_end(box, 24);
    gtk_widget_set_margin_top(box, 22);
    gtk_widget_set_margin_bottom(box, 18);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);

    markup = g_markup_printf_escaped(
        "<span size=\"x-large\" weight=\"bold\">Pulsa una tecla</span>");
    title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title), markup);
    g_free(markup);

    markup = g_markup_printf_escaped(
        "para <b>%s</b>  (%s)",
        keymap_note_name_es(midi_note), keymap_note_name(midi_note));
    hint = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hint), markup);
    g_free(markup);

    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), hint, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box),
                       gtk_label_new("Esc para cancelar"), FALSE, FALSE, 8);

    gtk_container_add(GTK_CONTAINER(catcher), box);
    gtk_container_add(GTK_CONTAINER(content), catcher);

    capture = g_new0(Capture, 1);
    capture->settings = settings;
    capture->dialog = dialog;
    capture->midi_note = midi_note;

    g_signal_connect(catcher, "key-press-event",
                     G_CALLBACK(capture_key_press), capture);
    g_object_set_data_full(G_OBJECT(dialog), "capture", capture, g_free);

    gtk_widget_show_all(dialog);
    gtk_widget_grab_focus(catcher);
}

static void on_key_button_clicked(GtkButton *button, gpointer data)
{
    Settings *settings = data;
    int midi_note = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "midi-note"));

    begin_capture(settings, midi_note);
}

static void on_clear_clicked(GtkButton *button, gpointer data)
{
    Settings *settings = data;
    int midi_note = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "midi-note"));

    keymap_set_key(&settings->work, midi_note, 0);
    settings_refresh(settings);
}

static void on_reset_clicked(GtkButton *button, gpointer data)
{
    Settings *settings = data;
    (void)button;

    keymap_reset_keys(&settings->work);
    settings_refresh(settings);
}

static void add_section_label(GtkGrid *grid, int row, const char *text)
{
    GtkWidget *label = gtk_label_new(NULL);
    char *markup = g_markup_printf_escaped("<b>%s</b>", text);

    gtk_label_set_markup(GTK_LABEL(label), markup);
    g_free(markup);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_widget_set_margin_top(label, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(label),
                                "section-label");
    gtk_grid_attach(grid, label, 0, row, 3, 1);
}

static void settings_run(App *app)
{
    Settings *settings = g_new0(Settings, 1);
    GtkWidget *dialog;
    GtkWidget *content;
    GtkWidget *info;
    GtkWidget *options;
    GtkWidget *scroll;
    GtkWidget *grid;
    GtkWidget *reset_button;
    GtkWidget *header_nota;
    GtkWidget *header_tecla;
    GtkWidget *header_accion;
    int row = 0;
    int midi;
    int response;

    settings->app = app;
    settings->work = app->keymap;

    dialog = gtk_dialog_new_with_buttons(
        "Configurar teclas — " APP_TITLE,
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "Cancelar", GTK_RESPONSE_CANCEL,
        "Guardar", GTK_RESPONSE_ACCEPT,
        NULL);
    settings->dialog = dialog;
    gtk_window_set_default_size(GTK_WINDOW(dialog), 640, 700);
    gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER_ON_PARENT);

    content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));

    info = gtk_label_new(
        "Pulsa el botón de una nota y, cuando aparezca la ventana de "
        "captura, pulsa la tecla que quieras asignarle. Una tecla solo "
        "puede estar asignada a una nota.");
    gtk_label_set_line_wrap(GTK_LABEL(info), TRUE);
    gtk_label_set_xalign(GTK_LABEL(info), 0.0);
    gtk_widget_set_margin_start(info, 12);
    gtk_widget_set_margin_end(info, 12);
    gtk_widget_set_margin_top(info, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(info),
                                "hint-label");
    gtk_box_pack_start(GTK_BOX(content), info, FALSE, FALSE, 0);

    options = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(options, 12);
    gtk_widget_set_margin_end(options, 12);
    gtk_widget_set_margin_top(options, 10);
    gtk_widget_set_margin_bottom(options, 6);

    gtk_box_pack_start(GTK_BOX(options),
                       gtk_label_new("Octavas visibles:"), FALSE, FALSE, 0);
    settings->octaves_spin =
        gtk_spin_button_new_with_range(2, 5, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(settings->octaves_spin),
                              CLAMP(settings->work.visible_octaves, 2, 5));
    gtk_box_pack_start(GTK_BOX(options), settings->octaves_spin,
                       FALSE, FALSE, 0);

    reset_button = gtk_button_new_with_label("Restablecer teclas");
    gtk_widget_set_tooltip_text(
        reset_button, "Vuelve a cargar el mapeo de teclas por defecto");
    g_signal_connect(reset_button, "clicked",
                     G_CALLBACK(on_reset_clicked), settings);
    gtk_box_pack_end(GTK_BOX(options), reset_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), options, FALSE, FALSE, 0);

    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 3);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_widget_set_margin_start(grid, 8);
    gtk_widget_set_margin_end(grid, 8);
    gtk_widget_set_margin_bottom(grid, 8);

    header_nota = gtk_label_new("Nota");
    header_tecla = gtk_label_new("Tecla asignada");
    header_accion = gtk_label_new("Acción");
    gtk_widget_set_halign(header_nota, GTK_ALIGN_START);
    gtk_widget_set_halign(header_tecla, GTK_ALIGN_START);
    gtk_widget_set_margin_top(header_nota, 6);
    gtk_widget_set_margin_top(header_tecla, 6);
    gtk_widget_set_margin_top(header_accion, 6);
    gtk_grid_attach(GTK_GRID(grid), header_nota, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), header_tecla, 1, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), header_accion, 2, row, 1, 1);
    row++;

    for (midi = KEYMAP_NOTE_MIN; midi <= KEYMAP_NOTE_MAX; midi++) {
        char *note_text;
        GtkWidget *note_label;
        GtkWidget *key_button;
        GtkWidget *clear_button;

        if (midi == KEYMAP_NOTE_MIN || midi % 12 == 0) {
            char section[32];
            g_snprintf(section, sizeof(section), "Octava %d",
                       midi / 12 - 1);
            add_section_label(GTK_GRID(grid), row, section);
            row++;
        }

        note_text = g_strdup_printf("%s   (%s)",
                                    keymap_note_name_es(midi),
                                    keymap_note_name(midi));
        note_label = gtk_label_new(note_text);
        g_free(note_text);
        gtk_widget_set_halign(note_label, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(note_label),
                                    "note-label");

        key_button = gtk_button_new_with_label("");
        gtk_widget_set_size_request(key_button, 150, -1);
        g_object_set_data(G_OBJECT(key_button), "midi-note",
                          GINT_TO_POINTER(midi));
        g_signal_connect(key_button, "clicked",
                         G_CALLBACK(on_key_button_clicked), settings);

        clear_button = gtk_button_new_with_label("✕");
        gtk_widget_set_tooltip_text(clear_button, "Quitar la tecla asignada");
        gtk_style_context_add_class(gtk_widget_get_style_context(clear_button),
                                    "flat");
        g_object_set_data(G_OBJECT(clear_button), "midi-note",
                          GINT_TO_POINTER(midi));
        g_signal_connect(clear_button, "clicked",
                         G_CALLBACK(on_clear_clicked), settings);

        gtk_grid_attach(GTK_GRID(grid), note_label, 0, row, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), key_button, 1, row, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), clear_button, 2, row, 1, 1);

        settings->key_buttons[midi - KEYMAP_NOTE_MIN] = key_button;
        settings->clear_buttons[midi - KEYMAP_NOTE_MIN] = clear_button;
        row++;
    }

    settings_refresh(settings);

    scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll, 600, 460);
    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_box_pack_start(GTK_BOX(content), scroll, TRUE, TRUE, 0);

    gtk_widget_show_all(dialog);

    response = gtk_dialog_run(GTK_DIALOG(dialog));
    if (response == GTK_RESPONSE_ACCEPT) {
        settings->work.visible_octaves =
            gtk_spin_button_get_value_as_int(
                GTK_SPIN_BUTTON(settings->octaves_spin));
        settings->work.visible_octaves =
            CLAMP(settings->work.visible_octaves, 2, 5);
        settings->work.base_octave =
            CLAMP(settings->work.base_octave, 0,
                  keymap_max_base_octave(&settings->work));

        app->keymap = settings->work;
        audio_set_volume((float)app->keymap.volume);
        update_view(app);

        if (app->volume_scale != NULL)
            gtk_range_set_value(GTK_RANGE(app->volume_scale),
                                app->keymap.volume * 100.0);

        app_save(app);
        if (app->status_label != NULL)
            gtk_label_set_text(GTK_LABEL(app->status_label),
                               "Configuración guardada.");
    }

    gtk_widget_destroy(dialog);
    g_free(settings);
}

static void on_settings_clicked(GtkButton *button, gpointer data)
{
    App *app = data;
    (void)button;

    settings_run(app);
    if (app->piano != NULL)
        gtk_widget_grab_focus(app->piano);
}

/* ------------------------------------------------------------------ */
/* Teclado del ordenador                                                */
/* ------------------------------------------------------------------ */

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event,
                             gpointer data)
{
    App *app = data;
    guint keyval;
    int midi_note;

    (void)widget;

    if (event->state & GDK_CONTROL_MASK) {
        if (event->keyval == GDK_KEY_Left) {
            shift_octave(app, -1);
            return TRUE;
        }
        if (event->keyval == GDK_KEY_Right) {
            shift_octave(app, 1);
            return TRUE;
        }
    }

    if (event->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK |
                        GDK_SUPER_MASK | GDK_META_MASK))
        return FALSE;

    if (event->keyval == GDK_KEY_Page_Up) {
        shift_octave(app, 1);
        return TRUE;
    }
    if (event->keyval == GDK_KEY_Page_Down) {
        shift_octave(app, -1);
        return TRUE;
    }

    if (event->is_modifier)
        return FALSE;

    keyval = normalize_keyval(event->keyval);
    if (keyval == 0)
        return FALSE;

    if (g_hash_table_contains(app->pressed_keys, GUINT_TO_POINTER(keyval)))
        return TRUE; /* autorrepeticion: ya esta sonando */

    midi_note = keymap_note_for_key(&app->keymap, keyval);
    if (midi_note < 0)
        return FALSE;

    g_hash_table_insert(app->pressed_keys, GUINT_TO_POINTER(keyval),
                        GINT_TO_POINTER(midi_note + 1));
    app_note_on(app, midi_note, 0.9);
    return TRUE;
}

static gboolean on_key_release(GtkWidget *widget, GdkEventKey *event,
                               gpointer data)
{
    App *app = data;
    guint keyval;
    gpointer value;

    (void)widget;

    if (event->is_modifier)
        return FALSE;

    keyval = normalize_keyval(event->keyval);
    if (keyval == 0)
        return FALSE;

    if (!g_hash_table_lookup_extended(app->pressed_keys,
                                      GUINT_TO_POINTER(keyval),
                                      NULL, &value))
        return FALSE;

    g_hash_table_remove(app->pressed_keys, GUINT_TO_POINTER(keyval));
    app_note_off(app, GPOINTER_TO_INT(value) - 1);
    return TRUE;
}

static gboolean on_focus_out(GtkWidget *widget, GdkEventFocus *event,
                             gpointer data)
{
    App *app = data;

    (void)widget;
    (void)event;

    app_panic(app);
    if (app->piano != NULL)
        piano_cancel_mouse(PIANO(app->piano));
    return FALSE;
}

/* ------------------------------------------------------------------ */
/* Construccion de la ventana                                           */
/* ------------------------------------------------------------------ */

static GtkWidget *flat_icon_button(const char *icon_name,
                                   const char *tooltip)
{
    GtkWidget *button =
        gtk_button_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(button, tooltip);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), "flat");
    return button;
}

static void install_css(void)
{
    static gboolean installed = FALSE;
    GtkCssProvider *provider;
    const char *css =
        ".range-label { font-family: monospace; font-weight: bold; "
        "               padding: 2px 8px; }"
        ".status-label { font-size: 12px; }"
        ".hint-label { font-size: 11px; opacity: 0.7; }"
        ".section-label { font-weight: bold; }"
        ".note-label { font-family: monospace; }";

    if (installed)
        return;
    installed = TRUE;

    provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static void build_window(App *app)
{
    GtkWidget *window;
    GtkWidget *header;
    GtkWidget *octave_box;
    GtkWidget *volume_box;
    GtkWidget *volume_icon;
    GtkWidget *settings_button;
    GtkWidget *content;
    GtkWidget *bottom;
    GtkWidget *sustain;
    GtkWidget *hint;
    GtkWidget *separator;
    const char *subtitle;

    install_css();

    app->window = window = gtk_application_window_new(app->application);
    gtk_window_set_title(GTK_WINDOW(window), APP_TITLE);
    gtk_window_set_default_size(GTK_WINDOW(window), 1120, 500);
    gtk_window_set_icon_name(GTK_WINDOW(window), "virtual-piano-ex");

    subtitle = audio_available()
        ? "Piano virtual · teclas configurables"
        : "Piano virtual · modo silencioso (sin dispositivo de audio)";

    header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), APP_TITLE);
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header), subtitle);
    gtk_window_set_titlebar(GTK_WINDOW(window), header);

    /* Controles de octava (izquierda). */
    octave_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(octave_box, GTK_ALIGN_CENTER);

    app->prev_button = flat_icon_button(
        "go-previous-symbolic",
        "Octava anterior (Ctrl+← o AvPág)");
    g_signal_connect(app->prev_button, "clicked",
                     G_CALLBACK(on_prev_clicked), app);
    gtk_box_pack_start(GTK_BOX(octave_box), app->prev_button, FALSE, FALSE, 0);

    app->range_label = gtk_label_new("C3 – C6");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->range_label),
                                "range-label");
    gtk_box_pack_start(GTK_BOX(octave_box), app->range_label, FALSE, FALSE, 0);

    app->next_button = flat_icon_button(
        "go-next-symbolic",
        "Octava siguiente (Ctrl+→ o RePág)");
    g_signal_connect(app->next_button, "clicked",
                     G_CALLBACK(on_next_clicked), app);
    gtk_box_pack_start(GTK_BOX(octave_box), app->next_button, FALSE, FALSE, 0);

    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), octave_box);

    /* Volumen y configuracion (derecha). */
    settings_button = gtk_button_new_with_label("Configurar teclas");
    gtk_widget_set_tooltip_text(
        settings_button, "Elegir que tecla del ordenador toca cada nota");
    g_signal_connect(settings_button, "clicked",
                     G_CALLBACK(on_settings_clicked), app);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), settings_button);

    volume_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(volume_box, GTK_ALIGN_CENTER);
    volume_icon = gtk_image_new_from_icon_name("audio-volume-high-symbolic",
                                               GTK_ICON_SIZE_BUTTON);
    gtk_box_pack_start(GTK_BOX(volume_box), volume_icon, FALSE, FALSE, 0);

    app->volume_scale = gtk_scale_new_with_range(
        GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(app->volume_scale), FALSE);
    gtk_widget_set_size_request(app->volume_scale, 110, -1);
    gtk_range_set_value(GTK_RANGE(app->volume_scale),
                        app->keymap.volume * 100.0);
    {
        char *tooltip = g_strdup_printf("Volumen: %d %%",
                                        (int)(app->keymap.volume * 100.0 + 0.5));
        gtk_widget_set_tooltip_text(app->volume_scale, tooltip);
        g_free(tooltip);
    }
    g_signal_connect(app->volume_scale, "value-changed",
                     G_CALLBACK(on_volume_changed), app);
    gtk_box_pack_start(GTK_BOX(volume_box), app->volume_scale, FALSE, FALSE, 0);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), volume_box);

    /* Contenido. */
    content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(window), content);

    app->piano = piano_new(&app->keymap);
    gtk_widget_set_size_request(app->piano, 640, 260);
    g_signal_connect(app->piano, "note-on",
                     G_CALLBACK(on_piano_note_on), app);
    g_signal_connect(app->piano, "note-off",
                     G_CALLBACK(on_piano_note_off), app);
    gtk_box_pack_start(GTK_BOX(content), app->piano, TRUE, TRUE, 0);

    separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(content), separator, FALSE, FALSE, 0);

    bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(bottom, 12);
    gtk_widget_set_margin_end(bottom, 12);
    gtk_widget_set_margin_top(bottom, 6);
    gtk_widget_set_margin_bottom(bottom, 7);

    sustain = gtk_toggle_button_new_with_label("Sostener");
    gtk_widget_set_tooltip_text(
        sustain, "Mantiene las notas al soltar las teclas (pedal)");
    g_signal_connect(sustain, "toggled",
                     G_CALLBACK(on_sustain_toggled), app);
    gtk_box_pack_start(GTK_BOX(bottom), sustain, FALSE, FALSE, 0);
    app->sustain_button = sustain;

    app->status_label = gtk_label_new("Listo");
    gtk_label_set_ellipsize(GTK_LABEL(app->status_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(app->status_label, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->status_label),
                                "status-label");
    gtk_box_pack_start(GTK_BOX(bottom), app->status_label, TRUE, TRUE, 0);

    hint = gtk_label_new("Clic para tocar  ·  Ctrl+←/→ cambia de octava");
    gtk_widget_set_halign(hint, GTK_ALIGN_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hint),
                                "hint-label");
    gtk_box_pack_end(GTK_BOX(bottom), hint, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(content), bottom, FALSE, FALSE, 0);

    g_signal_connect(window, "key-press-event",
                     G_CALLBACK(on_key_press), app);
    g_signal_connect(window, "key-release-event",
                     G_CALLBACK(on_key_release), app);
    g_signal_connect(window, "focus-out-event",
                     G_CALLBACK(on_focus_out), app);

    update_view(app);

    if (audio_available()) {
        gtk_label_set_text(GTK_LABEL(app->status_label),
                           "Listo. Pulsa una tecla o haz clic en el piano.");
    } else {
        gtk_label_set_text(GTK_LABEL(app->status_label),
                           "Audio no disponible: modo silencioso.");
    }
}

/* ------------------------------------------------------------------ */
/* Ciclo de vida                                                        */
/* ------------------------------------------------------------------ */

static void on_window_destroy(GtkWidget *widget, gpointer data)
{
    App *app = data;

    (void)widget;

    app_save(app);
    app_panic(app);
    app->piano = NULL;
    app->window = NULL;
    app->status_label = NULL;
    app->range_label = NULL;
    app->prev_button = NULL;
    app->next_button = NULL;
    app->volume_scale = NULL;
    app->sustain_button = NULL;
}

static void on_activate(GtkApplication *application, gpointer data)
{
    App *app = data;

    app->application = application;

    if (app->window != NULL) {
        gtk_window_present(GTK_WINDOW(app->window));
        return;
    }

    build_window(app);
    g_signal_connect(app->window, "destroy",
                     G_CALLBACK(on_window_destroy), app);
    gtk_widget_show_all(app->window);
    gtk_widget_grab_focus(app->piano);
}

int main(int argc, char *argv[])
{
    App *app;
    GError *error = NULL;
    int status;

    setlocale(LC_ALL, "");
    g_set_application_name(APP_TITLE);

    app = g_new0(App, 1);
    app->pressed_keys = g_hash_table_new(g_direct_hash, g_direct_equal);
    app->config_path = keymap_default_path();
    keymap_init_defaults(&app->keymap);

    if (!keymap_load(&app->keymap, app->config_path, &error)) {
        if (error != NULL) {
            g_printerr("No se pudo leer %s: %s\n",
                       app->config_path, error->message);
            g_clear_error(&error);
        }
    }

    if (!audio_init()) {
        /* El modo silencioso sigue siendo util para ver el teclado. */
    }
    audio_set_volume((float)app->keymap.volume);

    app->application = gtk_application_new(
        "org.virtualpianoex.VirtualPianoEX", G_APPLICATION_FLAGS_NONE);
    g_signal_connect(app->application, "activate",
                     G_CALLBACK(on_activate), app);

    status = g_application_run(G_APPLICATION(app->application), argc, argv);

    app_panic(app);
    audio_shutdown();

    g_object_unref(app->application);
    g_hash_table_destroy(app->pressed_keys);
    g_free(app->config_path);
    g_free(app);

    return status;
}
