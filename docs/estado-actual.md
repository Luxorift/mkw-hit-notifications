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

## Errores conocidos

- Calamar: el nivel de tinta se detecta (`VehicleMoveAction+0x1ac`) pero el atacante sale −1: la tinta llega más de
  3 s después del uso. Ampliar la ventana y validar.
- Captura vacía ocasional en series automáticas (el par se abre antes de la captura): solo del arnés.

## Objetos

| Estado | Objetos |
| --- | --- |
| Confirmado con aviso real | caparazón verde, rojo, azul; plátano; Bob-omb; flor de fuego; bumerán; martillo; superclaxon; rayo |
| Detectado (golpes entre bots), sin aviso propio capturado | estrella, megachampiñón, flor de hielo, caparazón dorado (coin shell), champiñón dorado |
| Pendiente | Bill Bala, triples (se atribuyen como el simple), Boo (aviso), calamar (ventana) |
| No atribuible | Kamek (no nombra víctima fiable), daños de enemigos/obstáculos invocados por Kamek |
