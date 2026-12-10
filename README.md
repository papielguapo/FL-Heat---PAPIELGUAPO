# FL HEAT — papielguapo

FL HEAT para Windows, VST3 de 64 bits y aplicación independiente. Dos motores, dos skins y enlace global entre instancias.

## HEAT y Harmonix

Selecciona el motor con **clic derecho → ENGINE → HEAT / Harmonix**. Los dos conservan los controles **Drive** y **Tone**.

- **HEAT:** motor Ocelot existente con su comportamiento de Drive y Tone.
- **Harmonix:** base no lineal **Ocelot**, usando las mismas tablas y recurrencias de HEAT, más un banco Chebyshev controlado: **12 pares a la derecha** (H2–H24) y **6 impares a la izquierda** (H3–H13). La base se introduce suavemente entre Drive 0 y 4 y domina a partir de 4. Ocelot puede aportar ambas familias y órdenes adicionales: el límite 12/6 corresponde al banco añadido, no al espectro completo.
- **Respuesta al nivel:** el banco mantiene su normalización, pero su excitación se atenúa con entradas bajas y crece con entradas fuertes. La base Ocelot conserva su saturación y compresión dependientes de la señal. No se aplica un compresor posterior ni se normaliza el volumen de cada pasaje.
- **Banco añadido:** Drive 0–8 mantiene la entrada acumulativa y separación inicial de 24 dB. Drive 8–10 abre progresivamente la curva al 25 %. Sus pesos de referencia van de −8 a −125 dB al máximo; el espectro final incluye la base, sus fases y la dinámica, por lo que esos extremos ya no describen cada pico de la salida híbrida.
- **Compensación de Harmonix:** estima la energía combinada de la base y el banco mediante una referencia periódica de 220 Hz a −6,02 dBFS. Depende de Drive/Tone/OS, queda fija mientras esos parámetros no cambian y se suaviza en 50 ms. No supera unidad ni persigue el nivel del audio. La saturación puede comprimir entradas fuertes y cambiar el nivel percibido de música.
- **Tone:** controla la red Ocelot de la base y la pre/posténfasis del banco añadido. Los estados de HEAT y de la base de Harmonix son independientes durante el cambio de motor.
- **Precisión y continua:** HEAT conserva su ruta de cálculo float original; la base de Harmonix usa la misma función con estados e interpolación double. El banco y el sobremuestreo siguen en 64 bits. Se elimina continua del banco y del residuo de la base; el silencio inicial es cero y la cola decae sin un suelo artificial persistente.
- **Compatibilidad:** se conservan parámetros, automatizaciones y skins. El sonido de sesiones guardadas en Harmonix cambia intencionadamente. HEAT conserva su comportamiento anterior.

La salida de Harmonix es ahora híbrida: no pretende separación espectral pura ni identidad sonora exacta con HEAT. La referencia de ruido de la versión Chebyshev anterior no describe automáticamente esta versión. La validación actual está en `Tests/ocelot-hybrid-validation.txt`.

El sobremuestreo **1x / 2x / 4x / 8x** se elige con clic derecho. **4x** es el valor inicial; **8x** ofrece mayor rechazo de aliasing para Harmonix. 1x no filtra los armónicos que rebasan Nyquist.

Haz **doble clic en el título HARMONIX/HEAT** para alternar entre vista completa y vista corta. La vista corta conserva título, calidad, botones y medidor; oculta los knobs sin cambiar sus valores. Otro doble clic recupera la altura completa. La vista elegida y el tamaño completo se guardan al cerrar el editor y en la sesión. También está disponible en clic derecho → Vista corta (sin knobs).

## Dos skins

- **Brushed Metal:** metal cepillado fotográfico, perillas metálicas móviles, botones con relieve, sombras y tornillos. Distribución vertical similar a Pro Tools.
- **Pro Tools:** tira clásica con controles biselados.

Las dos muestran el mismo medidor continuo de luz, con halo y reflejo de cristal, que sigue la envolvente RMS del audio de entrada con ataque de 8 ms y caída de 100 ms, y crece **desde el centro hacia ambos extremos**. Es azul con Drive negativo y ámbar con Drive positivo; no es un medidor de nivel de salida. Los extremos y el halo se difuminan para simular una luz interna.

![Brushed Metal](Screenshots/brushed-metal-harmonix.png)
![Pro Tools](Screenshots/pro-tools-harmonix.png)

## Tamaño y sesiones

Arrastra la esquina inferior derecha o usa **clic derecho → UI SIZE**. La ventana recuerda su tamaño al ocultarse/restaurarse y al cerrar/reabrir el editor. El tamaño, skin y motor se guardan en la sesión del DAW. La primera apertura de una instancia nueva sigue siendo compacta.

Las sesiones anteriores conservan Pro Tools cuando utilizaban esa skin; las demás skins antiguas se convierten en Brushed Metal. Los identificadores de Drive, Tone, Bypass, Link y Oversampling se conservan.

**LNK / IND:** LNK comparte Drive, Tone, Bypass, Oversampling y motor HEAT/Harmonix entre instancias del mismo proceso. IND controla una instancia por separado. La skin y el tamaño son individuales.

## Instalar

Cierra las instancias del plugin antes de sustituir el archivo. Copia la carpeta `FL HEAT.vst3` a:

```text
C:\Program Files\Common Files\VST3\FL HEAT.vst3
```

También puedes ejecutar `Install-FL-Heat.ps1` como administrador. Después vuelve a cargar el plugin o actualiza el escaneo de plugins del DAW. El ejecutable independiente está en `Binaries/FL HEAT.exe`.

## Compilar y comprobar

Requiere CMake 3.22+, Visual Studio con C++ y JUCE local (o acceso a la descarga configurada en CMake).

```powershell
cmake -S . -B build -DJUCE_PATH=C:/JUCE -DFLHEAT_BUILD_CHECKS=ON
cmake --build build --config Release --target FLHeat_All FLHeatChecks --parallel
build/FLHeatChecks_artefacts/Release/FLHeatChecks.exe C:/Temp/FLHeatChecks
```

Las comprobaciones ejercitan el motor real: espectro par/impar, órdenes superiores, crecimiento con Drive, Tone, silencio digital, sobrecarga, frecuencias de muestreo, sobremuestreo, enlace global, persistencia y capturas reales de los editores.

## CPU

Se cachean los coeficientes cuando los controles están quietos; Harmonix ejecuta únicamente su motor y los polinomios de la familia activa. El medidor actualiza su franja a 24 Hz sin repintar toda la skin.

En la prueba histórica del banco inicial de ocho órdenes, a 48 kHz, estéreo, bloques de 256 y 4x, la CPU bajó **27–30 % en HEAT** y **67–79 % en Harmonix** frente a la misma compilación previa a la optimización. Son medidas con controles quietos, sin interfaz; el resultado depende del equipo y de la automatización. HEAT conservó los 12 renders de referencia idénticos; la diferencia máxima de los 12 renders de Harmonix fue de −150,5 dBFS. Véase `Tests/cpu-validation.txt`; esas cifras de Harmonix corresponden al banco inicial, no al banco ampliado. La medición histórica del banco de 32 órdenes se guarda en `Tests/cpu-expanded.txt`. La medición del banco de doce órdenes anterior a autocompensación está en `Tests/cpu-twelve.txt`. La comprobación inicial de la autocompensación está en `Tests/autogain-validation.txt`. La comprobación anterior del banco atenuado está en `Tests/harmonic-balance-validation.txt`. La comprobación anterior de −8 a −30 dB está en `Tests/target-eight-validation.txt`. La versión anterior de doce órdenes por lado y sus medidas de ruido y CPU están en `Tests/open-curve-validation.txt`.

Para repetir la medición:

```powershell
build/FLHeatChecks_artefacts/Release/FLHeatChecks.exe C:/Temp/FLHeatChecks --benchmark C:/Temp/cpu.csv
```

La compilación entregada usa Release y `-DFLHEAT_ENABLE_LTO=OFF` para facilitar iteraciones. LTO puede activarse para evaluar su efecto en el equipo de destino; permanece activado por defecto al configurar un proyecto nuevo.

La curva final usa `−8 − 117 × (t − 0,25 × t × (1 − t))`, con `t = etapa / (cantidad − 1)` entre 0 y 1 para los doce pares o seis impares. Esto mantiene más altos los primeros que una recta y conserva exactamente los dos extremos. El cálculo del banco, sus estados y el sobremuestreo usan 64 bits antes de devolver audio de 32 bits al host. El motor HEAT 1x conserva su algoritmo; el sobremuestreo de los demás modos gana precisión numérica.

El botón de enlace muestra **LNK** activado e **IND** desactivado.

La referencia histórica de ruido del banco Chebyshev puro usa FFT coherente de 1 segundo con senoide de 220 Hz a −6,02 dBFS. En 4x, el pico residual fuera de los órdenes intencionados queda por debajo de −150 dBFS por bin. Ese dato no equivale al RMS agregado del residuo ni garantiza ese suelo con cualquier fuente; el ruido de entrada y la cuantización de 32 bits del host siguen presentes. Los resultados históricos con doce órdenes por lado, incluidos 1x/2x/8x, están en `Tests/open-curve-validation.txt`. Los datos actuales de 4x con doce pares y seis impares están en `Tests/twelve-six-validation.txt`.

En **Pro Tools**, el botón pequeño es **Bypass**. **OMITIR seleccionado = Individual**; apagado = Enlazado. En Brushed Metal se conserva LNK/IND y el botón ACTIVE/BYPASS. Las automatizaciones y los identificadores de parámetros se conservan.

La ruta de audio estable usa bucles especializados y evita reconstruir paquetes y consultar rampas por cada muestra cuando los controles están quietos. El silencio inicial de Harmonix evita evaluar el banco. La interfaz actualiza el medidor a 24 Hz y pausa sus consultas cuando el editor nativo no se muestra.

La comparación histórica de CPU de la versión con los botones PT reasignados, está en `Tests/pt-cpu-validation.txt`. Los 24 renders de referencia permanecen idénticos muestra por muestra. Las mejoras dependen del modo y ajuste; algunos casos no mejoran.

La versión anterior de doce pares y seis impares conservaba Chebyshev, Tone, autocompensación y sobremuestreo. Cachea los coeficientes y pesos entre bloques con controles quietos y recorre cada canal por separado en los bancos completos para facilitar mantener sus estados en registros. Los bancos completos usan límites de bucle constantes para permitir desenrollar la misma recurrencia Chebyshev; no modifica sus órdenes, pesos ni filtros. Su validación histórica está en `Tests/twelve-six-validation.txt`.
