# TIT MB

Compresor/expansor multibanda gratuito (VST3 / AU) de la suite TIT Audio. Licencia AGPLv3.

## Qué hace
- Hasta 6 bandas. Se crean con un clic en el espectro; se mueven arrastrando el punto, se ajustan arrastrando los crossovers (se pegan a los vecinos).
- Cuatro tipos de dinámica por banda: compresión hacia abajo / hacia arriba y expansión hacia abajo / hacia arriba, con threshold, range, ratio, knee, ataque, release, salida y lookahead.
- Crossovers Linkwitz-Riley de 24, 48, 72 o 96 dB/oct (suma plana).
- Por banda: solo, mute, bypass, canales (estéreo / L / R / Mid / Side), enlace estéreo, sidechain interno o externo, filtro paso alto/bajo del detector y sidechain libre (el detector escucha otra frecuencia).
- Curva de ganancia en tiempo real sobre el analizador (FFT, pre/post o ambos).
- Dry/Wet global, autogain, presets propios, A/B, copiar/pegar entre instancias, deshacer/rehacer.
- Proceso interno en 64 bits. Sin bandas, el plugin deja pasar la señal sin tocarla.

## Ataque y release
Los dos mandos van de 0 a 100 %. Por dentro cada uno equivale a un tiempo en milisegundos (los proyectos guardados con tiempos en ms siguen sonando igual):
- **Ataque:** 0 % = 0,1 ms (casi instantáneo), 100 % = 500 ms. Por defecto 59 % (20 ms).
- **Release:** 0 % = 1 ms (casi instantáneo), 100 % = 2500 ms. Por defecto 32 % (5 ms).

El recorrido del mando es casi logarítmico: la primera parte del giro (hasta un 30 %) cubre los tiempos muy cortos y el grueso de los milisegundos útiles está entre el 30 % y el 100 %. Tabla de equivalencias:

| Mando | Ataque | Release |
|---:|---:|---:|
| 0 % | 0,1 ms | 1 ms |
| 10 % | 0,1 ms | 1,01 ms |
| 20 % | 0,13 ms | 1,28 ms |
| 30 % | 0,41 ms | 3,78 ms |
| 40 % | 1,91 ms | 15 ms |
| 50 % | 7,21 ms | 51 ms |
| 60 % | 22 ms | 140 ms |
| 70 % | 56 ms | 334 ms |
| 80 % | 127 ms | 709 ms |
| 90 % | 262 ms | 1379 ms |
| 100 % | 500 ms | 2500 ms |

El ataque marca lo rápido que empieza a actuar la banda cuando la señal pasa el threshold (bajo = coge los transitorios, alto = los deja pasar). El release marca lo rápido que suelta cuando la señal vuelve a bajar (bajo = bombeo y más densidad, alto = más suave). El botón **A** (auto release) hace que el release se adapte solo: rápido tras golpes cortos y lento si la acción se mantiene; con A activo el mando de release se atenúa porque no se usa.

**Suelo del release en graves (para evitar distorsión).** Un release muy corto en una banda de graves sigue la propia onda de la señal y la deforma, y eso se oye como distorsión. Para evitarlo, el release real de una banda no baja de unos 800 ms divididos por la frecuencia central de la banda (por ejemplo, una banda de 20 a 150 Hz no baja de unos 15 ms, que son aproximadamente el 40 % del mando; una de 100 a 400 Hz, de unos 4 ms, el 30 %). Por encima de 1 kHz el suelo es de menos de 1 ms y no se nota. El mando de release no cambia: va siempre de 0 % (abajo) a 100 % (arriba) en todas las bandas. El suelo se aplica por dentro: si ajustas un release más corto que el suelo de esa banda, suena el suelo. El ataque no tiene suelo por frecuencia.

## Colores
Por defecto por orden de creación: roja, azul, verde, violeta, naranja y rosa. En Ajustes se pueden cambiar los colores y también asignarlos por rango de frecuencia.

## Compilar
`cmake -B build && cmake --build build --config Release --target TITMB_VST3` (JUCE 8 se descarga solo).
