# Hit Notifications Everywhere

Mod para Mario Kart World 1.8.0 en MKW Recomp. Extiende los avisos nativos «¡TOMA!» y «¡AY!» del modo Batalla a
Grand Prix, Carrera VS, Supervivencia y el resto de modos compatibles.

Estado: investigación de viabilidad. Ver [docs/viabilidad.md](docs/viabilidad.md).

## Estructura

- `docs/`: investigación y decisiones.
- `tools/analysis/`: scripts de análisis estático. Leen el juego desde la instalación del usuario.
- `src/`, `include/`, `tests/`: código del plugin (pendiente).
- `work/`: datos derivados del juego. Ignorado por git. Nunca se publica.

## Reglas

- Sin ROM, NUP, claves, firmware ni archivos del juego en el repositorio o en el ZIP.
- Ramas: `main` estable, `dev` integración, `feat/*` y `fix/*` desde `dev`.
- Commits: Conventional Commits en español.
