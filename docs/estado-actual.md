# Estado actual (2026-11-25) — camino a 1.0.0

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
- Logs de cada sesión en `runs\` (manual1-3, gp1, sv1, m1-all-items, sp2-split, ink2-5, rel1, mp2-teams, mp3, mp4,
  mpb4, sp1-reg …).

## Multijugador automatizado (un solo mando físico)

- `MKW_VIRTUAL_PADS=N` + mod de pruebas `pad-mirror` (`tools/padmirror`, nunca se distribuye): los mandos 2-4 siguen
  al 1; con LCLICK pulsado la tecla va solo al jugador 1, con RCLICK solo a los demás (`tools/harness/route.ps1`).
- `tools/harness/mp-setup.ps1 -Mode 2|3 -Players 2|3|4`: menú multijugador → ayudas de cada jugador.
  El jugador 1 ignora cambios de valor unos segundos tras abrir el menú (se espera 8 s). Comprobar siempre la captura
  `assists-after.png`: si J1 sigue en No, repetir LCLICK + tecla con pausas de 1,5 s.
- Rejilla de objetos: aparece tras confirmar reglas (y tras equipos). Secuencia ofensiva en `docs` de sesión: plátano,
  triple plátano, verde, triple verde, rojo, triple rojo, Bob-omb, flor de fuego, bumerán, martillo, superclaxon.
- `tools/harness/autorace.ps1 -Hold N`: mantiene A (Batalla no tiene autoaceleración).

## Terminado (evidencia real)

- Diseño híbrido atacante → víctima con panes nativos, alineado por matrices globales; animación escalonada.
- Modos: VS, Grand Prix, Supervivencia; Batalla reutiliza sus avisos como par sin duplicar.
- Coexistencia con Driver Outfit Selector (ambos plugins activos en GP y sesiones manuales).
- Filtro de equipos (`0x8f8b10`): 2J por equipos (mp2-teams), 8 golpes entre compañeros sin aviso, golpes contra
  rivales con aviso en el panel correcto.
- Pantalla dividida con golpes reales y build de distribución:
  - 3J (mp3): 14 avisos en los 3 paneles; el 4.º cuadrante (sin jugador) sin avisos.
  - 4J (mp4): 16 avisos en los 4 paneles; golpes entre jugadores dan «¡TOMA!» y «¡AY!» simultáneos en sus paneles.
  - Golpe repetido del mismo rival tras cerrar el aviso anterior: se muestra de nuevo (1→11 en 3J; 1→0 y 3→0 en 4J).
  - Batalla 4J (mpb4): 14 pares nativos en los 4 paneles, 0 avisos del plugin (sin duplicados).
- Correcciones de esta tanda:
  - Flecha invisible en el 2.º panel: el reloj del fundido era compartido; ahora uno por panel (`73962bf`).
  - Avisos espejados en los paneles derechos de 3J/4J (HUD con escala X negativa): colocación con signo de espejo,
    par desespejado y situado bajo los objetos a la derecha (`e930032`).
- Rendimiento (`perf:`): 1J VS 0,52 ms/s; 3J 0,50-0,75 ms/s; 4J 0,55-0,85 ms/s; Batalla 4J 0,50-0,75 ms/s
  (≈0,5 µs por llamada). FPS en pantalla dividida 20-26 (30 objetivo) lo limita el juego/GPU, no el plugin.
- 1J tras los cambios (sp1-reg): 5 avisos reales, mismo diseño y posición que antes.
- Batalla: la autoaceleración no existe en Batalla (el juego la bloquea); volante y objetos automáticos sí.
- Sin cierres en ninguna sesión.

## Candidato 1.0.0-rc.2 (funcionalidades congeladas)

- ZIP: `dist\hit-notifications-everywhere-1.0.0-rc.2-world-1.8.0-win-x64.zip` (`tools/package.ps1 -Version ...`):
  `hit-notifications/` con `plugin/hit-notifications.dll`, `README.txt` (EN), `LEEME.txt` (ES), `CHANGELOG.txt`,
  `MKW-Recomp-LICENSE.txt`. Sin herramientas, pad-mirror, logs, partidas ni recursos del juego. La DLL no contiene
  cadenas de depuración (los registros de nivel 2 solo existen con `HN_DEV`).
- Instalación limpia del ZIP en `testinstall`: 2J (rc2-2p) y 3J (rc2-3p) con golpes reales, versión rc.2 activa.
- Auditoría:
  - HUD reconstruido en la misma dirección (otra carrera/modo): el panel se reinicia y vuelve a buscar sus panes
    (`84515ff`, `012289c`). Antes: punteros a panes del HUD anterior.
  - Juego con código distinto (`-DHN_TEST_OTHER_BUILD`, runs\badsig): «code differs», ningún hook, aviso en pantalla,
    juego sigue sin cierre. Versión distinta de 1.8.0: el plugin no arranca (mensaje del gestor).
  - Hooks: 5 obligatorios (si falla uno, se detiene y avisa) + mensajes de objetos opcional. Lecturas guardadas por
    `readable`/alineación; estado compartido bajo spinlock; fundido y temporizadores por panel.
- A/B de rendimiento (GP 1J, mismo arranque y circuito; runs\ab-on, ab-off): carrera 30,0 / 30,0 / 29,9 / 29,9 fps con
  el mod y 30,0 / 30,0 / 29,9 / 29,9 sin él; 1 % bajo 28,6 / 28,4 / 26,8 frente a 29,0 / 28,4 / 27,8 (ruido de
  carga). Trabajo del plugin 0,49-0,63 ms por segundo.
- Evidencias: `dist\evidencias-1.0.0-rc.2\` (1J GP «¡TOMA!»/«¡AY!», 2J, 3J, 4J, Batalla 4J).

## 1.0.0-rc.3: énfasis del golpe

- Rebote breve del retrato del atacante y, 0,14 s después, del de la víctima (solo hojas `P_CharaIcon_00/01`).
  El atacante espera a que su retrato se asiente tras la entrada nativa (máx. 1 s). Menor amplitud en pantalla dividida.
- Pruebas cortas: 1J demo con traza (pop3), Batalla 4J real (popb4b: solo pares nativos, retratos estables), GP 1J
  real con la DLL del ZIP rc.3 (rc3-1p, 6 avisos).
- ZIP: `dist\hit-notifications-everywhere-1.0.0-rc.3-world-1.8.0-win-x64.zip` (SHA-256 en `dist\SHA256SUMS.txt`).

## Publicado: 1.0.0 (2026-11-25)

- GameBanana: https://gamebanana.com/mods/745421 («Hit Notifications Everywhere (MKW Recomp)», UI Edits, público).
  Créditos como el mod anterior (Luxorift, Nintendo, Adrià / MKW Recomp, Claude Code), tags y DevNotes.
- GitHub: https://github.com/Luxorift/mkw-hit-notifications (público; release v1.0.0 con el ZIP). Descarga verificada: SHA-256 idéntico al ZIP.
- `main` = etiqueta `v1.0.0` = `a6f5ba2`. ZIP: `dist\hit-notifications-everywhere-1.0.0-world-1.8.0-win-x64.zip`.
- Ficha, portada y galería: `dist\gamebanana\`. GameBanana rechaza el texto literal «STYLE=» en la descripción.
- Declaración de IA en GameBanana: código Major, textos Major, diseño Moderate, arte Minor, audio N/A.

## Archivo local (fuera de git)

- `archivo\investigacion-calamar-kamek.zip`: logs ink1-5, boot-gesso, manual3, c1-dump y volcados de `work\dump`.
- `archivo\logs-pruebas.zip`: el resto de logs de `runs\` (las rutas `runs\...` citadas arriba están ahí).
- `archivo\capturas-finales\`: mosaicos de evidencia (1J, 2J, 3J, 4J, Batalla).
- `work\main.img` se regenera con `tools/analysis/nsoimage.py`. `testinstall` se conserva como copia funcional.

## Compatibilidad 1.9.0 (rama feat/compatibilidad-1.9.0, 2026-12-10)

- Instalación principal: mkw-recomp 0.1.24 + juego 1.9.0 (build id f5d2aabb…). Copia de pruebas nueva `testinstall`
  (1.9.0, sin partidas ni mods personales; perfil de pruebas reutilizado). La de 1.8.0 queda en `testinstall-180`,
  pero ya no arranca partidas: su RomFS apunta a `Mario Kart World.nup`, que ya no existe.
- Perfiles por versión en el plugin (`HnProfile`): 1.8.0 y 1.9.0; cualquier otra versión se rechaza al iniciar.
  `src/hn_sigs_190.h` sale de `tools/analysis/sigs.py 190 tools/analysis/map-190.json`.
- `tools/analysis/port.py` busca cada ventana de firma de 1.8.0 en la nueva build con los campos relativos al PC
  enmascarados (confirma offsets de estructuras); ambiguos resueltos por vtables y puntos de llamada.
- Cambios reales en 1.9.0: `onMessage` de objetos reescrito (0xaecd30, mismos hashes), handle de la lista de
  corredores devirtualizado (0xbf350). Lo experimental del calamar no tiene perfil 1.9.0.
- mkw-recomp 0.1.24 cierra el juego si el código del juego escribe en la pila del plugin: los parámetros de salida van
  ahora a la pila del invitado (afecta a ambos perfiles).
- Validación 1.9.0 con golpes reales: GP (v190-gp), VS (v190-vs, Boo atribuido), Supervivencia (v190-sv), Batalla 2J en
  pantalla dividida (v190-b2, solo pares nativos). Plugin 0,5-0,73 ms/s, 30 fps. Driver Outfit Selector 1.1.2 activo a
  la vez en 1.9.0.

## Futuro

- Icono del objeto responsable del golpe.
- Calamar y Kamek (ver arriba).

## 1.0.1: retratos con la apariencia vigente (2026-12-11)

Fallo (capturas 51-54 del usuario, `runs/manual-comida1.log`): tras comer, el nombre del corredor es correcto pero el
retrato es el del aviso anterior de ese mismo control (Rey Boo, Bebé Rosalina, Luigi). No es «TOMA reutiliza AY»:
cada control conserva su propia textura anterior.

Causa (confirmada, `runs/food6.log`, `runs/food7.log`):
- El retrato (`P_CharaIcon_00`) muestra la textura que su material guarda en `+0x78`: objetos de 0xd0 bytes (vtable
  1.9.0 main+0x350fce8, 1.8.0 main+0x34ddcc0) con el nombre en `+0x20`, p. ej. `CommonCharaIcon_Driver_RosettaOffroad_00`.
- Al empezar la carrera se cargan las texturas de las variantes en juego. La comida solo cambia el hash de apariencia
  de la entrada (`+0x58`); el juego carga entonces la textura nueva (`CommonCharaIcon_Driver_RosettaCasual_00`), pero
  la búsqueda del aviso no la encuentra y no toca `+0x78`: queda la textura del aviso anterior.
- El minimapa usa otro juego de texturas (`MapIcon_*`), por eso se ve bien; no es reutilizable para el aviso.

Corrección (`portrait_fix`, tras la actualización nativa de cada control):
- Nombre exacto desde la tabla de diseño del juego (el árbol que lee main+0x4e20e0 en 1.9.0 / 0x4f3da0 en 1.8.0):
  hash `+0x58` -> conjunto de diseño -> su ruta de recurso `Gyml/PartsDesignSetEx/Driver_<variante>_00` (buscada en
  sus primeros 0x200 bytes, sin suponer desplazamiento) -> `CommonCharaIcon_Driver_<variante>_00`. En 1.9.0 `+0x148`
  guarda el nombre suelto: si existe y no coincide, no se enlaza nada (13/13 coinciden en `runs/hash1.log`).
- Búsqueda de la textura cargada con ese nombre exacto (vtable + nombre) alrededor de una textura de retrato ya vista
  en el mismo HUD; solo si hay exactamente una. Se resuelve una vez por aviso y corredor (no cada fotograma); cada
  fotograma solo se compara un puntero y, si difiere, se reescribe `+0x78`.
- Si no se encuentra, se mantiene el enlace del juego. La semilla de búsqueda y la caché se reinician con cada HUD.
- Firmas nuevas en `sigs.py` (árbol de diseño y vtable de texturas) para ambos perfiles.

Evidencia:
- `runs/fix1.log` (VS, solo comida, avisos demo): tras comer, el corredor 0 enlaza `RosettaCasual` en TOMA y en AY;
  captura `runs/fix1/n1z.png`.
- `runs/real2.log` (VS, golpes reales, verde/rojo/comida/Kamek): Kamek -> Goomba (Goomba -> Goomba, apariencias
  idénticas), vuelta a Donkey Kong, AY y TOMA correctos (`runs/real2/p1z-p4z.png`). Corrección real: TOMA Wario, el
  juego tenía `HeyhoRacing`.
- `runs/mp4p.log` (4J, avisos demo, con Driver Outfit Selector): avisos en los paneles 0, 2 y 3; panel derecho 3
  TOMA Lakitu corregido (el juego tenía Mario) (`runs/mp4p/q3z.png`); Mario -> Mario idénticos en el panel 2.

- `runs/manual-rc1.log`: prueba manual del usuario con rc.1 (comió dos veces): sin fallos.
- `runs/fix3.log` (nombre por ruta): 180 resoluciones, todas con textura; Kamek -> Topo Monty (`Totten`) del
  jugador y de otro corredor a la vez; corrección real Pukupuku (el juego tenía WarioDiner).
- 1.8.0 (`runs/v180fix.log`): el plugin arranca y pasa la comprobación de código con las firmas nuevas
  (`testinstall-180`), pero no se puede jugar: el NUP de 1.8.0 ya no existe. Sin prueba en partida.

Filtro de equipos no revalidado (no se toca). Publicado como 1.0.1 con aprobación del usuario.
ZIP: `tools/package.ps1 -Version 1.0.1` -> `dist/hit-notifications-everywhere-1.0.1-world-1.8.0-1.9.0-win-x64.zip`.
