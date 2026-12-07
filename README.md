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

## Ataque y release
Los dos mandos van en milisegundos:
- **Ataque:** de 0,1 ms a 500 ms (por defecto 20 ms).
- **Release:** de 1 ms a 2500 ms (por defecto 5 ms).
- El recorrido del mando es casi logarítmico: los valores cortos tienen mucho recorrido.

**Suelo del release en graves.** Un release muy corto en una banda de graves modula la onda y distorsiona. Por eso el release real de una banda no baja de unos 800 ms divididos por la frecuencia central de la banda (por ejemplo, una banda de 20 a 150 Hz no baja de unos 15 ms, aunque el mando marque menos; una de 100 a 400 Hz, de unos 4 ms). Por encima de 1 kHz el suelo es de menos de 1 ms y no se nota. El mando sigue mostrando el valor que pusiste. El ataque no tiene suelo por frecuencia.

## Colores
Por defecto por orden de creación: roja, azul, verde, violeta, naranja y rosa. En Ajustes se pueden cambiar los colores y también asignarlos por rango de frecuencia.

## Compilar
`cmake -B build && cmake --build build --config Release --target TITMB_VST3` (JUCE 8 se descarga solo).
