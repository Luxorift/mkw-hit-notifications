# Fase C: aviso híbrido atacante → víctima

Estado: 2026-11-24. Mario Kart World 1.8.0, MKW Recomp 0.1.18, plugin API 4. Rama `feat/fase-c-hibrido`.

## Diseño

«¡TOMA!» o «¡AY!» centrado arriba; debajo, el retrato y el nombre del atacante, una flecha → y el retrato y el nombre de
la víctima. Todo son panes del propio juego:

| Elemento | Origen |
| --- | --- |
| Atacante (retrato, nombre, explosión gris) | `UIControlRaceItemDamaged` (layout `Damage_00`) |
| Víctima (retrato, nombre, explosión naranja) | `UIControlRaceItemHit` (layout `Hit_00`) |
| Flecha | etiqueta de nombre del marcador de videochat de `Hit_00` (`L_VideoChat_00` › `T_Name_00`) con el glifo →, escrito con la función de texto del juego (`0x3ea8c0`) |
| «¡TOMA!» / «¡AY!» | `T_Msg_00` de cada layout; la explosión del otro corredor como en Batalla |

Posición: lado izquierdo del panel, bajo las ranuras de objeto, por encima de monedas y vueltas; lejos del kart, del
centro de la carretera, del minimapa y de la posición.

## Alineación exacta

Cada fotograma el plugin lee la matriz global de los panes (`+0x70`: escala `+0x70`, x `+0x7c`, y `+0x8c`) y resuelve
desde la del padre la posición y la escala locales que dejan:

- ambos retratos al mismo tamaño dibujado (75 px a 1080p) y a la misma altura;
- ambos nombres con el mismo cuerpo de letra (35,4 px) y centrados bajo su retrato; si los dos nombres no caben, se
  reducen juntos;
- la flecha a media distancia, a la altura de los retratos, en el hueco libre de la explosión;
- el encabezado centrado sobre el par.

Escribir posición o escala marca la matriz como pendiente (`+0x58` bit 4), como hacen los propios setters del juego.

## Animación

Reloj real (`QueryPerformanceCounter`): igual a 30 y 60 fps y con framegen.

| t | Evento |
| --- | --- |
| 0 ms | atacante (retrato, nombre, explosión) |
| 80 ms | flecha |
| 160 ms | víctima |
| 240 ms | encabezado |
| 1,84 s | sale el encabezado (200 ms) |
| 2,00 s | sale el conjunto (200 ms) |

Los cuerpos de ambos controles (`N_InOut_03`, `N_InOut_01`) no heredan su alfa (`+0x58` bit 1 a 0): el desvanecido de
cada hoja lo decide el plugin; las animaciones In y el sonido «Hit» siguen siendo los nativos. Un aviso nuevo sobre uno
abierto devuelve ambos controles a Cerrado con el cambio de estado del juego (`0x584ac0`) y entra sin repetir la
entrada escalonada: no hay cortes ni colas.

## Atribución

| Fuente | Señal | Atacante |
| --- | --- | --- |
| Golpes (caparazones, plátano, bomba, flores, bumerán, martillo, estrella, megachampiñón, Bill Bala, superclaxon, caparazón azul) | reacción del kart `[[sim+0x18]+0x150]` tipo `+0x20` | `+0x28`, puesto por el juego |
| Rayo | reacción 6 sin atacante | quien envió `0x84e1afa3` a los componentes de objetos en los 3 s previos; nunca la propia víctima |
| Boo | `0xcea3d908` (objetivo) antes de `0x9e81adb6` (16) | quien usó el Boo; víctima = objetivo |
| Calamar | nivel de tinta `VehicleMoveAction+0x1ac` sube de 0 | único usuario de calamar en los 3 s previos; si hay dos, nadie |
| Kamek | `0x9e81adb6` (22) identifica al usuario; `0xda5dd553` no nombra a la víctima de forma fiable | sin aviso |
| Daños de enemigos u obstáculos invocados por Kamek | reacción sin atacante | sin aviso |

Equipos: sin aviso entre compañeros (`0x8f8b10`, como el remitente de Batalla).
Batalla: el plugin no genera avisos; los nativos del juego se muestran como par.
