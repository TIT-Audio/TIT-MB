# TIT MB

Compresor/expansor multibanda gratuito (VST3 / AU) de la suite TIT Audio. Licencia AGPLv3.

## Qué hace
- Hasta 6 bandas. Se crean con un clic en el espectro; se mueven arrastrando el punto, se ajustan arrastrando los crossovers (se pegan a los vecinos).
- Cuatro tipos de dinámica por banda: compresión hacia abajo / hacia arriba y expansión hacia abajo / hacia arriba, con threshold, range, ratio, knee, ataque, release, salida y lookahead.
- Crossovers Linkwitz-Riley de 24, 48, 72 o 96 dB/oct (suma plana).
- Por banda: solo, mute, bypass, canales (estéreo / L / R / Mid / Side), enlace estéreo, sidechain interno o externo, filtro paso alto/bajo del detector y sidechain libre (el detector escucha otra frecuencia).
- Curva de ganancia en tiempo real sobre el analizador (barritas o FFT, pre/post).
- Dry/Wet global, autogain, presets propios, A/B, copiar/pegar entre instancias, deshacer/rehacer.
- Proceso interno en 64 bits. Sin bandas, el plugin deja pasar la señal sin tocarla.

## Colores
Por defecto por orden de creación: roja, azul, verde, violeta, naranja y rosa. En Ajustes se pueden cambiar los colores y también asignarlos por rango de frecuencia.

## Compilar
`cmake -B build && cmake --build build --config Release --target TITMB_VST3` (JUCE 8 se descarga solo).
