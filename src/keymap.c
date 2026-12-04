#include "keymap.h"

#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <errno.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Nombres                                                             */
/* ------------------------------------------------------------------ */

static const char *const note_names[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static const char *const note_names_es[12] = {
    "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"
};

#define NAME_POOL 8
#define NAME_LEN  16

static const char *rotating_name(char pool[NAME_POOL][NAME_LEN], int *index,
                                 const char *prefix, int octave)
{
    char *buf = pool[*index];
    *index = (*index + 1) % NAME_POOL;
    g_snprintf(buf, NAME_LEN, "%s%d", prefix, octave);
    return buf;
}

const char *keymap_note_name(int midi_note)
{
    static char pool[NAME_POOL][NAME_LEN];
    static int index = 0;
    int pc, octave;

    if (midi_note < 0 || midi_note > 127)
        return "?";

    pc = midi_note % 12;
    octave = midi_note / 12 - 1;
    return rotating_name(pool, &index, note_names[pc], octave);
}

const char *keymap_note_name_es(int midi_note)
{
    static char pool[NAME_POOL][NAME_LEN];
    static int index = 0;
    int pc, octave;

    if (midi_note < 0 || midi_note > 127)
        return "?";

    pc = midi_note % 12;
    octave = midi_note / 12 - 1;
    return rotating_name(pool, &index, note_names_es[pc], octave);
}

const char *keymap_key_name(guint keyval)
{
    static char pool[NAME_POOL][64];
    static int index = 0;
    char *buf = pool[index];
    gunichar uc;
    const char *name;

    index = (index + 1) % NAME_POOL;

    if (keyval == 0)
        return "-";

    switch (keyval) {
    case GDK_KEY_space:     return "Espacio";
    case GDK_KEY_Return:    return "Intro";
    case GDK_KEY_BackSpace: return "Retroceso";
    case GDK_KEY_Tab:       return "Tab";
    case GDK_KEY_Escape:    return "Esc";
    case GDK_KEY_Delete:    return "Supr";
    case GDK_KEY_Insert:    return "Ins";
    case GDK_KEY_Home:      return "Inicio";
    case GDK_KEY_End:       return "Fin";
    case GDK_KEY_Page_Up:   return "RePag";
    case GDK_KEY_Page_Down: return "AvPag";
    case GDK_KEY_Left:      return "\xe2\x86\x90"; /* <- */
    case GDK_KEY_Right:     return "\xe2\x86\x92"; /* -> */
    case GDK_KEY_Up:        return "\xe2\x86\x91"; /* ^  */
    case GDK_KEY_Down:      return "\xe2\x86\x93"; /* v  */
    case GDK_KEY_Shift_L:
    case GDK_KEY_Shift_R:   return "Mayus";
    case GDK_KEY_Control_L:
    case GDK_KEY_Control_R: return "Ctrl";
    case GDK_KEY_Alt_L:
    case GDK_KEY_Alt_R:     return "Alt";
    case GDK_KEY_Super_L:
    case GDK_KEY_Super_R:   return "Super";
    case GDK_KEY_Caps_Lock: return "BloqMayus";
    default:
        break;
    }

    uc = gdk_keyval_to_unicode(keyval);
    if (uc != 0 && g_unichar_isprint(uc)) {
        int len;
        if (g_unichar_islower(uc))
            uc = g_unichar_toupper(uc);
        len = g_unichar_to_utf8(uc, buf);
        buf[CLAMP(len, 0, 63)] = '\0';
        return buf;
    }

    name = gdk_keyval_name(keyval);
    if (name == NULL)
        return "?";
    g_strlcpy(buf, name, sizeof(pool[0]));
    return buf;
}

/* ------------------------------------------------------------------ */
/* Utilidades internas                                                 */
/* ------------------------------------------------------------------ */

static gboolean note_in_range(int midi_note)
{
    return midi_note >= KEYMAP_NOTE_MIN && midi_note <= KEYMAP_NOTE_MAX;
}

static void set_key_raw(KeyMap *km, int midi_note, guint keyval)
{
    if (note_in_range(midi_note))
        km->keys[midi_note - KEYMAP_NOTE_MIN] = keyval;
}

void keymap_set_key(KeyMap *km, int midi_note, guint keyval)
{
    int i;

    if (!note_in_range(midi_note))
        return;

    if (keyval != 0) {
        for (i = 0; i < KEYMAP_NOTE_COUNT; i++) {
            int other = KEYMAP_NOTE_MIN + i;
            if (other != midi_note && km->keys[i] == keyval)
                km->keys[i] = 0;
        }
    }
    set_key_raw(km, midi_note, keyval);
}

guint keymap_get_key(const KeyMap *km, int midi_note)
{
    if (!note_in_range(midi_note))
        return 0;
    return km->keys[midi_note - KEYMAP_NOTE_MIN];
}

int keymap_note_for_key(const KeyMap *km, guint keyval)
{
    int i;

    if (keyval == 0)
        return -1;

    for (i = 0; i < KEYMAP_NOTE_COUNT; i++) {
        if (km->keys[i] == keyval)
            return KEYMAP_NOTE_MIN + i;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Mapeo por defecto                                                   */
/* ------------------------------------------------------------------ */

static void apply_default_keys(KeyMap *km)
{
    static const struct {
        int offset;   /* semitonos desde C3 (MIDI 48) */
        guint key;
    } defaults[] = {
        {  0, GDK_KEY_z }, {  1, GDK_KEY_s }, {  2, GDK_KEY_x },
        {  3, GDK_KEY_d }, {  4, GDK_KEY_c }, {  5, GDK_KEY_v },
        {  6, GDK_KEY_g }, {  7, GDK_KEY_b }, {  8, GDK_KEY_h },
        {  9, GDK_KEY_n }, { 10, GDK_KEY_j }, { 11, GDK_KEY_m },
        { 12, GDK_KEY_q }, { 13, GDK_KEY_2 }, { 14, GDK_KEY_w },
        { 15, GDK_KEY_3 }, { 16, GDK_KEY_e }, { 17, GDK_KEY_r },
        { 18, GDK_KEY_5 }, { 19, GDK_KEY_t }, { 20, GDK_KEY_6 },
        { 21, GDK_KEY_y }, { 22, GDK_KEY_7 }, { 23, GDK_KEY_u },
        { 24, GDK_KEY_i }, { 25, GDK_KEY_9 }, { 26, GDK_KEY_o },
        { 27, GDK_KEY_0 }, { 28, GDK_KEY_p }
    };
    guint i;

    for (i = 0; i < G_N_ELEMENTS(defaults); i++)
        keymap_set_key(km, 48 + defaults[i].offset, defaults[i].key);
}

void keymap_reset_keys(KeyMap *km)
{
    memset(km->keys, 0, sizeof(km->keys));
    apply_default_keys(km);
}

void keymap_init_defaults(KeyMap *km)
{
    memset(km, 0, sizeof(*km));
    km->base_octave = 3;
    km->visible_octaves = 3;
    km->volume = 0.8;
    apply_default_keys(km);
}

/* ------------------------------------------------------------------ */
/* Rango visible                                                       */
/* ------------------------------------------------------------------ */

int keymap_max_base_octave(const KeyMap *km)
{
    int n = CLAMP(km->visible_octaves, 2, 5);
    return MAX(0, 8 - n);
}

void keymap_visible_range(const KeyMap *km, int *first_midi, int *last_midi)
{
    int n = CLAMP(km->visible_octaves, 2, 5);
    int octave = CLAMP(km->base_octave, 0, keymap_max_base_octave(km));
    int first = (octave == 0) ? KEYMAP_NOTE_MIN : 12 * (octave + 1);
    int last = 12 * (octave + n + 1);

    /* A0..C8: el piano de 88 teclas no llega a B0 ni pasa de C8. */
    first = CLAMP(first, KEYMAP_NOTE_MIN, KEYMAP_NOTE_MAX);
    last = CLAMP(last, KEYMAP_NOTE_MIN, KEYMAP_NOTE_MAX);

    if (first_midi)
        *first_midi = first;
    if (last_midi)
        *last_midi = last;
}

/* ------------------------------------------------------------------ */
/* Archivo de configuracion                                            */
/* ------------------------------------------------------------------ */

char *keymap_default_path(void)
{
    const char *env = g_getenv("VPEX_CONFIG");
    char *dir;
    char *path;

    if (env != NULL && *env != '\0')
        return g_strdup(env);

    dir = g_build_filename(g_get_user_config_dir(), "virtual-piano-ex", NULL);
    path = g_build_filename(dir, "keymap.conf", NULL);
    g_free(dir);
    return path;
}

gboolean keymap_save(const KeyMap *km, const char *path, GError **error)
{
    GString *out = g_string_new(NULL);
    char *dir = g_path_get_dirname(path);
    gboolean ok;
    int i;

    if (g_mkdir_with_parents(dir, 0700) != 0) {
        g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno),
                    "No se pudo crear el directorio %s", dir);
        g_free(dir);
        g_string_free(out, TRUE);
        return FALSE;
    }
    g_free(dir);

    g_string_append(out,
        "# Virtual Piano EX v2.07 - mapa de teclas\n"
        "# Generado automaticamente; puedes editarlo a mano.\n"
        "version 1\n");
    g_string_append_printf(out, "base_octave %d\n", km->base_octave);
    g_string_append_printf(out, "visible_octaves %d\n", km->visible_octaves);
    {
        char volume_buffer[G_ASCII_DTOSTR_BUF_SIZE];
        g_ascii_formatd(volume_buffer, sizeof(volume_buffer), "%.3f",
                        CLAMP(km->volume, 0.0, 1.0));
        g_string_append_printf(out, "volume %s\n", volume_buffer);
    }
    g_string_append(out, "\n# nota  tecla (none = sin asignar)\n");

    for (i = 0; i < KEYMAP_NOTE_COUNT; i++) {
        guint key = km->keys[i];
        const char *name = key ? gdk_keyval_name(key) : NULL;
        if (name == NULL || *name == '\0')
            name = "none";
        g_string_append_printf(out, "key %d %s\n", KEYMAP_NOTE_MIN + i, name);
    }

    ok = g_file_set_contents(path, out->str, (gssize)out->len, error);
    g_string_free(out, TRUE);
    return ok;
}

gboolean keymap_load(KeyMap *km, const char *path, GError **error)
{
    KeyMap tmp;
    GError *local_error = NULL;
    gchar *contents = NULL;
    gchar **lines;
    gsize length = 0;
    int i;
    gboolean any_key_section = FALSE;

    if (!g_file_get_contents(path, &contents, &length, &local_error)) {
        if (g_error_matches(local_error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
            g_clear_error(&local_error);
            return FALSE;
        }
        g_propagate_error(error, local_error);
        return FALSE;
    }
    (void)length;

    keymap_init_defaults(&tmp);
    memset(tmp.keys, 0, sizeof(tmp.keys));

    lines = g_strsplit(contents, "\n", -1);
    for (i = 0; lines[i] != NULL; i++) {
        char *line = g_strstrip(lines[i]);
        char command[32];
        char keyname[64];
        int value;

        if (*line == '\0' || *line == '#')
            continue;

        if (g_str_has_prefix(line, "base_octave")) {
            if (sscanf(line, "%31s %d", command, &value) == 2)
                tmp.base_octave = CLAMP(value, 0, 8);
        } else if (g_str_has_prefix(line, "visible_octaves")) {
            if (sscanf(line, "%31s %d", command, &value) == 2)
                tmp.visible_octaves = CLAMP(value, 2, 5);
        } else if (g_str_has_prefix(line, "volume")) {
            char volume_text[64];
            if (sscanf(line, "%31s %63s", command, volume_text) == 2) {
                char *end = NULL;
                char *comma = strchr(volume_text, ',');
                double volume;

                /* Acepta tambien el formato decimal con coma. */
                if (comma != NULL)
                    *comma = '.';
                volume = g_ascii_strtod(volume_text, &end);
                if (end != volume_text)
                    tmp.volume = CLAMP(volume, 0.0, 1.0);
            }
        } else if (g_str_has_prefix(line, "key ")) {
            if (sscanf(line, "%31s %d %63s", command, &value, keyname) == 3) {
                guint key = 0;
                any_key_section = TRUE;
                if (g_ascii_strcasecmp(keyname, "none") != 0) {
                    key = gdk_keyval_from_name(keyname);
                    if (key == GDK_KEY_VoidSymbol)
                        key = 0;
                }
                if (note_in_range(value))
                    tmp.keys[value - KEYMAP_NOTE_MIN] = key;
            }
        }
    }
    g_strfreev(lines);
    g_free(contents);

    /* Archivo valido aunque no tenga claves: respeta un mapa vacio. */
    if (!any_key_section)
        apply_default_keys(&tmp);

    tmp.base_octave = CLAMP(tmp.base_octave, 0, keymap_max_base_octave(&tmp));

    *km = tmp;
    return TRUE;
}
