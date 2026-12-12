# Geometry-dash-mod-optimizer-s4

Mod de [Geode](https://geode-sdk.org) para Geometry Dash **2.2081 y 2.2091** (Windows y móvil) que saca los máximos FPS posibles **sin dar ventaja a los jugadores**.

## Qué hace

- Desbloquea el límite de FPS de **render** (30 a 1000, o sin límite).
- Contador de FPS opcional (esquina configurable).

## Garantía de juego limpio

El mod solo intercepta `CCApplication::setAnimationInterval`, es decir, cuántas veces por segundo se dibuja la pantalla.
**No** toca TPS, física, hitboxes, input, velocidad, ni el tiempo de los intentos, y **no** oculta ni cambia objetos.
Un intento es idéntico con o sin el mod; solo se ve más fluido.

## Compilar

Necesitas el [Geode SDK y la CLI](https://docs.geode-sdk.org/getting-started/):

```sh
geode build
```

El workflow de GitHub Actions (`.github/workflows/build.yml`) compila para Windows, macOS, Android e iOS y sube el
`.geode` combinado como artefacto.

## Notas

- En móvil el techo real lo marca la tasa de refresco de la pantalla.
- `mod.json` usa `"gd": "*"` por plataforma para que el mismo `.geode` cargue en 2.2081 y 2.2091.
- Ajusta el campo `"geode"` de `mod.json` a la versión del SDK que uses.
