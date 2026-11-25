# Estado actual (2026-11-24)

Rama `feat/fase-c-hibrido`, último commit `5a2eacf`. `main` y `dev` = `4e4c4a3` (solo viabilidad). Árbol limpio.
Detalle técnico: `docs/viabilidad.md`, `docs/fase-a.md`, `docs/fase-c.md`. No repetir esas investigaciones.

## Instalación de pruebas

- `D:\Proyectos\mkw-hit-notifications\testinstall` (copia aislada; MKW Recomp 0.1.18, juego 1.8.0).
- Mods: `hit-notifications` (build de `5a2eacf`) y `selector-outfits` (copia de la versión del usuario).
- Partida de prueba: volante inteligente, autoaceleración y objetos automáticos en Sí.
- Lanzador manual: `testinstall\Probar-Hit-Notifications.bat` (1080p, pantalla completa, ambos mods, registro activo).
- Registro: `testinstall\logs\mkw.log`, líneas `plugin: hit:`, `notice:`, `pair:`, `item:`.
- Logs guardados en `runs\` (m1-all-items, gp1, sv1, r3/r4-special, sp2-split, c16/c17-real, c19-battle).

## Terminado (evidencia real)

- Detección por reacción del kart con atacante del juego; sin avisos entre bots ni falsos positivos observados.
- Diseño híbrido: atacante → víctima, panes nativos, alineación por matrices globales (75 px / 35,4 px a 1080p).
- Animación escalonada (0/80/160/240 ms; salida encabezado 1,84 s, conjunto 2,0 s), reloj real.
- Aviso nuevo sobre uno abierto: reinicio de controles, sin mismo corredor a ambos lados.
- Modos: VS, Grand Prix, Supervivencia, Batalla (en Batalla se reutilizan los avisos del juego como par).
- Rayo: atribuido a quien lo usó (GP real: «¡AY!» Bebé Daisy → Rosalina).
- Coexistencia con Driver Outfit Selector: ambos plugins cargan y enganchan (GP).

## Parcial

- Pantalla dividida 2 y 4 jugadores: el par se coloca y escala en cada panel; validado con avisos demo, no con golpes
  reales entre jugadores humanos. Con 4 mandos virtuales el juego abrió 4 paneles.
- Boo: el juego da usuario y objetivo (`0xcea3d908`), aviso implementado; sin captura real todavía.
- Filtro de equipos: implementado (`0x8f8b10`), sin prueba en VS por equipos.
- Rendimiento: sin medición formal; sin caídas visibles en las sesiones.

## Sesión manual 1 (runs/manual1.log, 41 avisos)

- Boo confirmado: «¡TOMA!» al robar (3 casos) y «¡AY!» Koopa → Rosalina al recibirlo. Boo sin objetivo
  (`Boo on racer -1`) = champiñón nativo, sin aviso: correcto.
- Estrella confirmada («¡TOMA!» 2 casos). Plátano de rival confirmado («¡AY!» 3 casos).
- Plátano sin aviso: el registro no guardaba reacciones sin atacante. El jugador soltó 15 plátanos propios; un plátano
  propio (atacante = víctima) o caído sin dueño no da aviso, igual que en Batalla. Desde `0ecb40a+1` cada reacción sin
  aviso queda registrada (`hit: racer N reaction T without notice (attacker A)`).
- Bill Bala: el jugador no lo recibió (62 usos de bots). Evidencia de bots: un Bill Bala produce una reacción normal con
  atacante (`racer 12 hit by racer 4`, 0,5 s después de su uso): ya cubierto, sin evento adicional que inventar.
- Calamar: no salió en la sesión.

## Errores conocidos

- Calamar: la tinta llega más de 3 s después del uso. Ventana ampliada a 8 s (`GESSO_DELAY_MAX`); el registro mide el
  retraso real (`... ms after the last Blooper`). Sin validar.
- Kamek: `0xda5dd553` no nombra víctimas de forma fiable: sin aviso.
- Captura vacía ocasional en series automáticas: solo del arnés.

## Objetos

| Estado | Objetos |
| --- | --- |
| Confirmado con aviso real del jugador | caparazones verde, rojo y azul; plátano (rival); Bob-omb; flores de fuego y hielo*; bumerán; martillo; superclaxon; rayo; estrella; Boo |
| Confirmado entre bots (sin aviso del jugador) | Bill Bala, megachampiñón, caparazón dorado, champiñón dorado |
| Pendiente de validar | calamar (ventana 8 s), triples (se atribuyen como el simple) |
| Sin aviso por diseño | plátano propio o sin dueño, Boo sin robo, Kamek, daños de enemigos u obstáculos de Kamek |

\* flor de hielo: reacción 4 confirmada entre bots.
