# Viabilidad: Hit Notifications Everywhere

Mario Kart World 1.8.0 (NSO `main` build id `d00e4f399e411d0613aa8d26b1c02fef`), MKW Recomp con API de plugins 4.
Fecha: 2026-11-23. Análisis estático del ejecutable de la instalación del usuario. Nada probado aún en el juego.

Todas las direcciones son desplazamientos dentro del módulo `main` (sumar `api->module_base("main")`).

## 1. Hallazgos verificados

### 1.1 La interfaz nativa existe en todos los modos

`setup/src/recomp/hud-classes-180.tsv` (tabla del propio port) declara:

| Layout | Clase | Pertenece a |
| --- | --- | --- |
| `Hit_00` («¡TOMA!») | part | `RaceInfo_1`, `RaceInfo_2`, `RaceInfo_4` |
| `Damage_00` («¡AY!») | part | `RaceInfo_1`, `RaceInfo_2`, `RaceInfo_4` |

`RaceInfo_1/2/4` es el HUD de carrera de 1, 2 y 3-4 jugadores. Es el mismo HUD en Grand Prix, VS, Supervivencia y
Batalla. Por tanto los avisos ya están cargados en todos los modos y en pantalla dividida, cada jugador con su panel.

### 1.2 Clases de control

| Clase | Getter de tipo | Creación | Campo en la página |
| --- | --- | --- | --- |
| `UIControlRaceItemHit` | `0x2488550` | `0xcdd040` (init `0xcdd100`) | página RaceInfo `+0x780` |
| `UIControlRaceItemDamaged` | `0x24877b0` | `0xcdd760` | página RaceInfo `+0x788` |

La página RaceInfo las crea en `0xc4a370` (llamadas en `0xc4b0d0` y `0xc4b12c`), sin condición de modo visible en
ese tramo. Vtable de `UIControlRaceItemHit`: `0x36151a8`.

Panes que busca el init de `Hit` (`0xcdd100`):

- `T_Name_00`: nombre del corredor (campo `+0x1c0`).
- `P_CharaIcon_00`: **un único** retrato (campo `+0x1c8`, también enlazado en `+0x2c0`).
- `L_Hit_00`, `L_VideoChat_00` (cara de videochat, parte `VideoChat_00`).
- Animaciones: `CharaChange`, `In`, `Out`, `LR`, `VideoChat` (tabla `0x3615250`).
- Estados: `EState::cIn`, `cOpened`, `cOut`, `cClosed`. `cOpened` cierra tras `0x78` = 120 fotogramas.

### 1.3 El evento

Ambos controles reciben el mismo mensaje del motor. El campo `+4` del mensaje es un hash de tipo:

- `0x89fac60e`: impacto. Dos enteros (`0x774b40` los extrae): **víctima** y **atacante** (índices de corredor).
- `0xb5bec23d`: un entero (`0x773010`); probable reinicio o cierre por corredor. Sin confirmar.

Manejadores (llamados directamente desde el despachador de la página en `0x7920f8`):

- `Damaged::onMessage` `0x2487330`: exige víctima == corredor local del panel (`0x4e9e60`), atacante válido y
  distinto. Guarda pendiente en `+0x284`, atacante en `+0x280`, víctima en `+0x288`.
- `Hit::onMessage` `0x2488130`: exige atacante == corredor local, víctima distinta. Guarda pendiente en `+0x27c`,
  víctima en `+0x278`, atacante en `+0x280`.
- Ambos ignoran el mensaje si `[[ctrl+0x48]+8]+0x4c != 1` y si el corredor mostrado es el mismo que el último
  (`+0x2b8/+0x2bc` y `+0x2c0/+0x2c4`): antiduplicado nativo.

Remitentes de `0x89fac60e`: `0x23b6830` y `0x23b6d50` (este último virtual, vtable `0x3601490`), más `0x23b8090` y
`0x23b8150` (vtable `0x3601690`). Dos clases hermanas con base común. Comprueban equipo (`0x8f8b10`): no avisan
entre compañeros.

## 2. Lo que falta confirmar

1. **Dónde se restringe a Batalla.** Hipótesis principal: las dos clases remitentes solo existen en Batalla, así que en
   carrera nadie envía `0x89fac60e`. Alternativa: el remitente existe pero un chequeo lo corta. Se resuelve con una
   sonda de una partida de Batalla y una carrera VS (registro de llamadas a `0x23b6d50` y `0x23b8150`).
2. Qué evento genérico de impacto (con dueño del objeto) existe en carrera para alimentar el aviso.
3. Significado exacto de `[[ctrl+0x48]+8]+0x4c` y del mensaje `0xb5bec23d`.

## 3. Restricciones de la API (v4)

- `override_address` solo intercepta llamadas indirectas (vtable, punteros, PLT). Las llamadas directas no.
  `0x2487330`/`0x2488130` se llaman directo: no se pueden enganchar, pero sí alimentar.
- No hay API de layouts ni de eventos. El overlay del plugin solo dibuja rectángulos y texto: no sirve para retratos.
- `call()` permite ejecutar código del juego desde un override, en hilo del juego.

## 4. Arquitectura propuesta

Plugin independiente (`mods/hit-notifications/plugin/hit-notifications.dll`), sin `romfs/` ni `exefs/`:

1. Al cargar el juego, comprobar `game_version == "1.8.0"` y verificar firmas: instrucciones del hash en `0x2488164` y
   `0x2487364`, vtable `0x36151a8`, getters de tipo. Si algo no coincide, no enganchar nada y mostrar un aviso.
2. Enganchar un punto virtual del daño genérico de kart (por localizar) que conozca víctima y dueño del objeto.
3. En ese hilo del juego, entregar el aviso a los controles nativos del panel de cada jugador local, con los mismos
   campos que escribe el juego (`pendiente`, `víctima`, `atacante`). La máquina de estados nativa hace el resto:
   retrato, nombre localizado, animación `In`, 120 fotogramas, `Out`.
4. En Batalla no hacer nada: el juego ya envía su aviso. Así no hay duplicados.

Ventajas: cero archivos del juego en el ZIP, aspecto 100 % nativo, pantalla dividida resuelta por el propio HUD, sin
dependencia de una versión concreta de mkw-recomp (solo API 4).

## 5. Diseño híbrido (dos retratos y flecha)

El layout nativo `Hit_00`/`Damage_00` tiene **un solo** retrato (`P_CharaIcon_00`) y un nombre. No hay pane de flecha
ni segundo retrato. Opciones:

| Opción | Cómo | Fidelidad | Riesgo |
| --- | --- | --- | --- |
| A. Nativo tal cual | «¡TOMA!» + víctima, «¡AY!» + atacante | Idéntico a Batalla | Bajo |
| B. Layout modificado en `romfs/` | Añadir 2.º retrato y flecha al `.bflyt` | Alta | Distribuye un archivo del juego modificado; choca con otros mods de HUD; depende de la versión del archivo |
| C. Clonar panes en tiempo real | El plugin duplica `P_CharaIcon_00` con la función de copia de panes del propio juego y reutiliza una flecha existente del juego | Alta | Ingeniería inversa extra de `nn::ui2d`; más frágil |
| D. Overlay del plugin | Dibujar encima | Baja: el overlay no admite imágenes | No viable |

Recomendación: prototipo con A (valida lo difícil: evento, atacante, víctima, modos, pantalla dividida). Después,
C como capa opcional sobre A, con vuelta automática a A si alguna firma no coincide. B queda descartada por la regla
de no distribuir archivos del juego.

## 6. Herramientas

`tools/analysis/` (Python 3.12 + numpy + capstone + lz4, cargador NSO del propio mkw-recomp):

- `nsoimage.py`: descomprime `exefs/main` de la instalación y guarda la imagen reubicada en `work/` (ignorado).
- `xrefs.py`: índice ADRP/ADD/LDR y saltos; búsquedas `str`, `ref`, `callers`, `ptr`, `func`.
- `disasm.py`: desensamblado anotado con cadenas y destinos.
- `const32.py`: localiza constantes de 32 bits (MOVZ + MOVK), útil para hashes de mensajes.
