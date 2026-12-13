# Geometry-dash-mod-optimizer-s4

Mod de [Geode](https://geode-sdk.org) para Geometry Dash **2.2081 y 2.2091** (Windows, Android y macOS) para sacar los máximos FPS.

## Qué hace

- Desbloquea el límite de FPS de **render** (30 a 1000, o sin límite).
- Botón **FPS** en el menú de pausa con todos los interruptores.
- Contador de FPS opcional (esquina configurable).
- Perfil de rendimiento opcional: ms de lógica y dibujado, lotes y quads por frame.
- Opciones visuales, todas **apagadas por defecto**:
  - Quitar partículas, efecto de muerte, sacudida de cámara.
  - Quitar fondo, fondo medio, suelo, estelas y ola, decoración, brillo (glow), barra de progreso.

- Quitar shaders de los niveles.
- Ventana **Experimentales** (con aviso previo y descripción de cada una; apagadas por defecto): partículas a mitad de frecuencia, culling cada N frames, FPS configurables en menús y en pausa, liberar texturas al entrar, sin partículas fuera de pantalla.

## Qué NO toca

Física, TPS, hitboxes, noclip, input, velocidad ni tiempos de intento.
Ojo: las opciones de quitar fondo, suelo, estelas o decoración cambian lo que ves y pueden afectar la visibilidad del nivel;
úsalas bajo tu criterio (y las reglas de tu leaderboard o competencia).
Al apagar una de ellas, el elemento vuelve al reiniciar el nivel.

## Compilar

Necesitas el [Geode SDK y la CLI](https://docs.geode-sdk.org/getting-started/):

```sh
geode build
```

GitHub Actions (`.github/workflows/build.yml`) compila para Windows, macOS y Android y sube el `.geode` combinado como artefacto.

## Notas

- En móvil el techo real lo marca la tasa de refresco de la pantalla.
- `mod.json` usa `"gd": "*"` por plataforma para que el mismo `.geode` cargue en 2.2081 y 2.2091.
