# Fase A: avisos nativos fuera de Batalla

Estado: 2026-11-23. Mario Kart World 1.8.0, MKW Recomp 0.1.18, plugin API 4.

## Cómo funciona

1. **Detección.** La actualización virtual de cada kart (`main+0x1dede0`, vtable `0x362fc20`) corre en todos los
   modos. Tras ella, el plugin lee el componente de reacción del kart:
   `actualizador+0x48 → kart`, `kart+0x88 → +0x160 → sim`, `sim+0x10 → +0x10 = índice del corredor`,
   `sim+0x18 → +0x150 → reacción`. En la reacción, `+0x20` es el tipo (−1 = ninguna; 1 trompo, 3 voltereta o
   explosión, 4 y 8 otros) y `+0x28` el atacante. El juego copia el atacante de la información del golpe
   (`0x66e36c`) y lo pone a −1 cuando no la hay (`0x66e9c8`). Una reacción nueva con atacante distinto de la víctima
   es un golpe.
2. **Entrega.** Antes de la actualización por fotograma de `UIControlRaceItemHit` (`main+0x3689b0`) y
   `UIControlRaceItemDamaged` (`main+0x4f7d90`), el plugin escribe los campos que escribe el mensaje de Batalla:
   - Hit: víctima `+0x278`, atacante `+0x280`, pendiente `+0x27c`.
   - Damaged: atacante `+0x280`, víctima `+0x288`, pendiente `+0x284`.

   La máquina de estados del juego hace el resto. El estado Cerrado (`0x19f970` y `0x19f910`) espera 30
   fotogramas y pasa a Entrando. Entrando (`0x2487a70` y `0x2486c70`) vuelve a comprobar que el atacante (o la
   víctima) es el corredor del panel. Después pone el retrato y el nombre (`0xd3d200`), la animación y el sonido
   «Hit». Abierto dura 120 fotogramas; un golpe nuevo con el aviso abierto cambia el personaje (`CharaChange`).
3. **Batalla.** Las reglas de Batalla actualizan su componente (`0x23b6230` y `0x23b7ef0`). Si lo hicieron en el
   último segundo, el plugin no entrega nada: el juego ya muestra sus avisos.
4. **Reglas** (`src/hn_events.c`, con pruebas en `tests/`):
   - Solo el golpe más reciente para cada aviso.
   - Nada de más de 1,5 s, como tras una pausa.
   - La misma pareja víctima-atacante no se repite en 0,7 s.
   - El cursor es propio de cada control, uno por panel en pantalla dividida.
5. **Seguridad.** Antes de enganchar nada se comprueban 109 palabras de código y 7 entradas de vtable de la versión
   1.8.0 (`src/hn_sigs_180.h`, generado por `tools/analysis/sigs.py`), leyendo solo memoria confirmada con
   `VirtualQuery`. Si algo no coincide, el mod no instala hooks y muestra un aviso.

## Resultados

| Prueba | Resultado |
| --- | --- |
| Carga y firmas (0.1.18) | `hit-notifications 0.1.0: active` |
| VS, te golpea un bot | «¡AY!» con retrato y nombre (Bebé Peach, visto por el usuario) |
| VS, entrega forzada (sonda) | «¡AY!» Bebé Mario; «¡TOMA!»: estados In → Opened y 120 fotogramas |
| Batalla de globos, CPU difícil | 75 golpes detectados, 0 avisos del plugin: solo los nativos |
| Pruebas unitarias | 8 de 8 |

## Pendiente

- Grand Prix y Supervivencia, varios objetos, nombres y variantes, pantalla dividida, rendimiento.
- El aviso del calamar (tinta) no es una reacción de daño: hay que localizar a quien la lanzó.
- Compañeros de equipo en VS por equipos: el juego no los avisa en Batalla (`0x8f8b10`); aquí falta ese filtro.
- Posición: «¡AY!» aparece en el centro, sobre el kart, como en Batalla. Se moverá a una zona libre del HUD.
