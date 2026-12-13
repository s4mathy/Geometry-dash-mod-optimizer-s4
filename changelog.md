# v1.5.1

- Los FPS en menús y en pausa ahora son configurables (10 a 240): botones - y + en la ventana Experimentales, o el slider en los ajustes del mod. Nunca suben del FPS objetivo.

# v1.5.0

- Los experimentos ahora están en su propia ventana "Experimentales" (botón en la ventana del botón FPS). Al entrar sale un aviso de que pueden fallar y hay que pulsar OK. Cada experimento tiene un botón (i) con la descripción de lo que hace.
- Nuevos experimentos: pausa a 60 FPS, liberar texturas al entrar a un nivel, sin partículas fuera de pantalla.
- Nueva opción: quitar shaders de los niveles.

# v1.4.0

Experimentos de render (todos apagados por defecto, cada uno con su interruptor en el botón FPS de la pausa):

- EXP: partículas a mitad de frecuencia (menos CPU con muchas partículas).
- EXP: culling cada N frames (N configurable de 2 a 6). Con FPS altos casi no se nota; puede aparecer algún objeto tarde.
- EXP: limitar FPS a 60 en menús (fuera de niveles y editor).

# v1.3.2

- Compatible con Geometry Dash 2.2091 (Geode 6): ahora hay un .geode para cada versión del juego.
  - `optimizer-s4-2.2081.geode` para GD 2.2081 (Geode 5).
  - `optimizer-s4-2.2091.geode` para GD 2.2091 (Geode 6.1.0 o posterior).
- Cada .geode sirve para Windows y Android.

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
