# v1.3.1

- Arreglado: crash al pulsar el botón FPS en la pausa (la lista de opciones tenía un conteo mal puesto y dejaba un texto vacío). Ahora el tamaño se calcula solo.

# v1.3.0

- Nuevo: perfil de rendimiento. Muestra ms de lógica y de dibujado por frame, lotes y quads dibujados, junto al contador de FPS.
- Sirve para medir qué pesa más en cada nivel antes de optimizar el renderizado.

# v1.2.0

- Quitar partículas ahora también evita armar su geometría (menos CPU).
- Nueva opción: quitar brillo (glow) de los objetos. Aplica al cargar el nivel.
- Nueva opción: quitar barra de progreso y porcentaje.

# v1.1.0

- Botón FPS en el menú de pausa con interruptores.
- Nuevas opciones: quitar partículas, efecto de muerte, fondo, fondo medio, suelo, estelas y ola, decoración y sacudida de cámara.

# v1.0.0

- Primera versión: desbloqueo de FPS de render, contador de FPS, un solo `.geode` para 2.2081 y 2.2091.
