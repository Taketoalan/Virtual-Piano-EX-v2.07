# Virtual Piano EX v2.07

Piano virtual escrito en **C** con interfaz **GTK3**. Dibuja un teclado de
piano de 88 notas (A0–C8), sintetiza el sonido en tiempo real con **ALSA** y
permite **configurar libremente qué tecla del ordenador toca cada nota**.

## Icono de la Aplicación
![icono](data/virtual-piano-ex.svg)

## Captura de Ventana Principal de la Aplicación
![img1](data/img1.png)

## Captura de la Ventana de configuración de la Aplicación
![img2](data/img2.png)

## Características

- Teclado de piano dibujado con Cairo, con teclas blancas y negras.
- Sonido polifónico (hasta 48 voces) generado por software, sin samples.
- Volumen general y **pedal de sostenido**.
- Desplazamiento por las 88 notas en varias octavas (2 a 5 octavas visibles).
- Cada nota puede asignarse a cualquier tecla del ordenador desde un diálogo.
- Una tecla solo puede pertenecer a una nota: al reasignarla, se libera de la
  nota anterior.
- Etiquetas de nota y de tecla asignada directamente sobre el piano.
- Pulsación con el ratón (también con arrastre/glissando); la altura vertical
  del clic ajusta la intensidad.
- Configuración persistente en `~/.config/virtual-piano-ex/keymap.conf`.
- Si no hay dispositivo de audio, la aplicación sigue funcionando en modo
  silencioso.

## Dependencias

En Debian/Ubuntu/Linux Mint:

```bash
sudo apt install build-essential libgtk-3-dev libasound2-dev
```

## Compilar y ejecutar

```bash
make
./virtual-piano-ex
```

También puedes usar:

```bash
make run
```

## Instalar en el sistema

```bash
sudo make install
```

Se instala el binario en `/usr/local/bin`, el lanzador de escritorio y el
icono. Para instalarlo solo para tu usuario:

```bash
make install PREFIX="$HOME/.local"
```

Asegúrate de que `$HOME/.local/bin` esté en el `PATH` y actualiza la base de
datos de escritorio si es necesario:

```bash
update-desktop-database "$HOME/.local/share/applications"
```

## Cómo usar la interfaz

| Acción | Cómo |
| --- | --- |
| Tocar una nota | Pulsa su tecla o haz clic sobre la tecla del piano |
| Cambiar de octava | Botones `‹` / `›` de la cabecera, `Ctrl+←` / `Ctrl+→`, `RePág` / `AvPág` |
| Mantener notas | Activa el botón **Sostener** |
| Cambiar volumen | Deslizador del altavoz en la cabecera |
| Configurar teclas | Botón **Configurar teclas** |
| Cambiar octavas visibles | En el diálogo de configuración, «Octavas visibles» (2–5) |
| Quitar una asignación | Botón `✕` de la fila correspondiente |
| Restablecer el mapa | Botón **Restablecer teclas** del diálogo |

Dentro de la ventana de captura de tecla, pulsa la tecla que quieras asignar;
`Esc` cancela. Al guardar, la configuración se escribe en disco.

## Mapa de teclas por defecto

El mapeo inicial cubre **C3–E5** con el esquema clásico de dos filas:

- Fila inferior (teclas blancas): `Z X C V B N M`
- Sostenidos inferiores: `S D G H J`
- Fila superior (teclas blancas): `Q W E R T Y U I O P`
- Sostenidos superiores: `2 3 5 6 7 9 0`

```
C3  C#3 D3  D#3 E3  F3  F#3 G3  G#3 A3  A#3 B3
Z   S   X   D   C   V   G   B   H   N   J   M

C4  C#4 D4  D#4 E4  F4  F#4 G4  G#4 A4  A#4 B4  C5  C#5 D5  D#5 E5
Q   2   W   3   E   R   5   T   6   Y   7   U   I   9   O   0   P
```

Puedes reasignar cualquiera de las 88 notas, incluidas las que no tienen tecla
por defecto.

## Archivo de configuración

Ruta por defecto:

```
~/.config/virtual-piano-ex/keymap.conf
```

Puedes usar otra ruta con la variable de entorno `VPEX_CONFIG`:

```bash
VPEX_CONFIG=/ruta/a/mi-mapa.conf ./virtual-piano-ex
```

Formato (se puede editar a mano):

```
version 1
base_octave 3
visible_octaves 3
volume 0.800

# nota  tecla (none = sin asignar)
key 21 none
key 48 z
key 49 s
...
```

Los nombres de tecla son los de GDK (`z`, `comma`, `space`, `F5`, `Return`…).
`none` deja la nota sin tecla.

## Estructura del proyecto

```
virtual-piano-ex/
├── Makefile
├── data/
│   ├── virtual-piano-ex.desktop
│   └── virtual-piano-ex.svg
└── src/
    ├── main.c      Ventana, teclado del ordenador y diálogo de configuración
    ├── piano.c/.h  Widget del piano (Cairo, ratón, señales de nota)
    ├── keymap.c/.h Mapa nota ↔ tecla y persistencia
    └── audio.c/.h  Sintetizador polifónico y salida ALSA
```

## Solución de problemas

- **No suena nada / «modo silencioso»**: comprueba que ALSA tenga un
  dispositivo de salida por defecto (`aplay -l`, `speaker-test`). El
  sintetizador usa el dispositivo `default` de ALSA.
- **El teclado del ordenador no responde**: haz clic sobre el piano para que
  la ventana tenga el foco. Evita mantener `Ctrl`/`Alt` pulsados, salvo para
  los atajos de octava.
- **Wayland**: GTK3 funciona a través de XWayland; el audio sigue siendo ALSA.
- **Se pierden notas al cambiar de ventana**: es intencionado; al perder el
  foco se silencian todas las notas para evitar teclas “pilladas”.

## Licencia

MIT. Consulta `LICENSE`.
