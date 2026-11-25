# Estado actual (2026-11-24) — camino a 1.0.0

Rama `feat/fase-c-hibrido`; último commit: `git log -1`. `main`/`dev` = `4e4c4a3`. Versión del plugin: `1.0.0-rc.1`.
Detalle técnico: `docs/viabilidad.md`, `docs/fase-a.md`, `docs/fase-c.md`. No repetir esas investigaciones.

## Builds

- Distribución (por defecto): `tools/build.ps1 [-Install]`. Sin modo demo, espejo de mandos, investigación ni calamar.
  `MKW_HIT_NOTIFICATIONS_LOG=1` (máximo 1): una línea por golpe, aviso y efecto, y `perf:` cada minuto.
- Desarrollo: `tools/build.ps1 -Dev` (`HN_DEV`): demo, espejo de mandos, investigación, registro de nivel 2.
- Calamar experimental: `-DHN_EXPERIMENTAL_BLOOPER` (no incluido en ninguna build).

## Instalación de pruebas

- `D:\Proyectos\mkw-hit-notifications\testinstall` (copia aislada; MKW Recomp 0.1.18, juego 1.8.0).
- Lanzador manual: `testinstall\Probar-Hit-Notifications.bat` (1080p, pantalla completa, hit-notifications y
  selector-outfits, registro activo). Partida con volante inteligente, autoaceleración y objetos automáticos.
- Logs de cada sesión en `runs\` (manual1-3, gp1, sv1, m1-all-items, sp2-split, ink2-5, rel1 …).

## Terminado (evidencia real)

- Diseño híbrido atacante → víctima con panes nativos, alineado por matrices globales; animación escalonada.
- Modos: VS, Grand Prix, Supervivencia; Batalla reutiliza sus avisos como par sin duplicar.
- Coexistencia con Driver Outfit Selector (ambos plugins activos en GP y sesiones manuales).
- Rendimiento (rel1, VS 30 fps, 24 corredores): 87 446 llamadas por minuto, 0,52 ms de trabajo del plugin por
  segundo (0,35 µs por llamada), velocidad del juego 1,00x.
- Sin cierres en ninguna sesión desde la fase C.

## Pendiente para 1.0.0

- Filtro de equipos: implementado (`0x8f8b10`), sin prueba real.
- Pantalla dividida 2/3/4 jugadores con golpes reales: colocación por panel validada con avisos demo (2 y 4).

## Futura actualización

- Calamar: varios calamares marcan a cada víctima (2-14 candidatos en 70 subidas de tinta); sin registro del juego
  que una tinta con su calamar. Código conservado bajo `HN_EXPERIMENTAL_BLOOPER`; logs `runs\manual3`, `ink2/3/5`.
- Kamek: `0xda5dd553` no nombra víctimas de forma fiable.

## Objetos (pruebas manuales + logs)

| Estado | Objetos | Evidencia |
| --- | --- | --- |
| Confirmado con el jugador | caparazones verde, rojo y azul; plátano (rival); Bob-omb; flor de fuego; bumerán; martillo; superclaxon; rayo; estrella; Boo; plátano y caparazón verde triples | manual1-2, gp1, sv1, m1 |
| Confirmado entre bots | Bill Bala, megachampiñón, flor de hielo, caparazón dorado, champiñón dorado | m1, manual1 |
| Sin aviso por diseño | plátano propio o sin dueño, Boo sin robo (champiñón) | manual1-2 (`without notice`) |
| Futura actualización | calamar, Kamek | — |
