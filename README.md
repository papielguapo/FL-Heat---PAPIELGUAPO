# FL HEAT — papielguapo

FL HEAT para Windows, VST3 de 64 bits y aplicación independiente. Dos motores, dos skins y enlace global entre instancias.

## HEAT y Harmonix

Selecciona el motor con **clic derecho → ENGINE → HEAT / Harmonix**. Los dos conservan los controles **Drive** y **Tone**.

- **HEAT:** motor Ocelot existente con su comportamiento de Drive y Tone.
- **Harmonix:** un máximo de **12 armónicos pares a la derecha** (**2, 4, 6…24**) y **6 impares a la izquierda** (**3, 5, 7, 9, 11, 13**). La excitación crece **de forma acumulativa, siguiendo el comportamiento de uso de HEAT**: el primero se mantiene dominante y sigue ganando intensidad mientras crecen los superiores. Ningún armónico ya presente baja al aumentar Drive. El motor sigue siendo Chebyshev; no es una copia espectral exacta de HEAT.
- **Zona suave:** en Drive 0–8 el primero crece desde cerca de −125 dB en el ajuste mínimo hasta −24 dB relativos a la fundamental. Los siguientes quedan inicialmente en una escalera descendente de 24 dB; los que están por debajo de −125 dB permanecen desactivados.
- **Apretón:** Drive 8–10 aumenta todos los presentes y da progresivamente más peso a los superiores. La escalera se abre progresivamente hasta la curva final, sin invertir su orden. El empuje adicional alcanza 16 dB; al máximo la escalera calibrada queda en **−8 a −125 dB relativos a la fundamental**, con curva abierta al **25 %**. La energía calculada del banco añadido se limita al 66 % del RMS de la señal directa en la referencia, permitiendo esa escalera antes de autocompensar la salida. No hay un recortador de muestras: los picos de música aún pueden variar.
- **Compensación fija de Harmonix:** calcula la ganancia de salida según Drive, Tone y la energía prevista del banco armónico; queda fija mientras esos ajustes no cambian y no sigue el nivel instantáneo del audio. Mantiene las proporciones relativas entre armónicos y usa la misma ganancia en ambos canales, con transición de 50 ms. Es una compensación estimada sobre la referencia de calibración, no un compresor ni un limitador: con música el nivel percibido y los picos pueden variar. No aumenta ganancia por encima de unidad ni amplifica el ruido al buscar un nivel objetivo. HEAT conserva su procesamiento anterior.
- **Referencia de nivel:** senoide de 220 Hz, Tone 0. Los niveles relativos cambian con la frecuencia, Tone, música y seguimiento de envolvente. Los armónicos por encima de Nyquist no pueden aparecer como frecuencias válidas en la salida. El ajuste conserva los parámetros y sus identificadores, pero cambia el sonido de las sesiones existentes que usan Harmonix.
- **Tone en Harmonix:** reutiliza los coeficientes y las recurrencias de preénfasis y posténfasis de HEAT a intensidad de referencia fija, aplicados al banco armónico. Así Drive aumenta la intensidad sin caídas intermedias por cancelación.
- No se genera ruido, oscilación ni dither. El silencio digital permanece en cero. Se elimina DC del banco par y se suavizan los cambios de controles y motor.
- Los polinomios se normalizan mediante un detector de pico con retención y se escalan al nivel de entrada. La salida puede superar 0 dBFS al sumar armónicos: deja margen en el mezclador.

La separación en armónicos puros de Chebyshev se cumple para una senoide normalizada de referencia. Con música, señales compuestas o niveles cambiantes también hay intermodulación y seguimiento de envolvente; no se promete separación espectral absoluta. Consulta la [referencia matemática de Chebyshev en Csound](https://csound.com/docs/manual/chebyshevpoly.html).

El sobremuestreo **1x / 2x / 4x / 8x** se elige con clic derecho. **4x** es el valor inicial; **8x** ofrece mayor rechazo de aliasing para Harmonix. 1x no filtra los armónicos que rebasan Nyquist.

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

La referencia de ruido usa FFT coherente de 1 segundo con senoide de 220 Hz a −6,02 dBFS. En 4x, el pico residual fuera de los órdenes intencionados queda por debajo de −150 dBFS por bin. Ese dato no equivale al RMS agregado del residuo ni garantiza ese suelo con cualquier fuente; el ruido de entrada y la cuantización de 32 bits del host siguen presentes. Los resultados históricos con doce órdenes por lado, incluidos 1x/2x/8x, están en `Tests/open-curve-validation.txt`. Los datos actuales de 4x con doce pares y seis impares están en `Tests/twelve-six-validation.txt`.

En **Pro Tools**, el botón pequeño es **Bypass**. **OMITIR seleccionado = Individual**; apagado = Enlazado. En Brushed Metal se conserva LNK/IND y el botón ACTIVE/BYPASS. Las automatizaciones y los identificadores de parámetros se conservan.

La ruta de audio estable usa bucles especializados y evita reconstruir paquetes y consultar rampas por cada muestra cuando los controles están quietos. El silencio inicial de Harmonix evita evaluar el banco. La interfaz actualiza el medidor a 24 Hz y pausa sus consultas cuando el editor nativo no se muestra.

La comparación histórica de CPU de la versión con los botones PT reasignados, está en `Tests/pt-cpu-validation.txt`. Los 24 renders de referencia permanecen idénticos muestra por muestra. Las mejoras dependen del modo y ajuste; algunos casos no mejoran.

La versión de doce pares y seis impares conserva Chebyshev, Tone, autocompensación y sobremuestreo. Cachea los coeficientes y pesos entre bloques con controles quietos y recorre cada canal por separado en los bancos completos para facilitar mantener sus estados en registros. Los bancos completos usan límites de bucle constantes para permitir desenrollar la misma recurrencia Chebyshev; no modifica sus órdenes, pesos ni filtros. La validación actual está en `Tests/twelve-six-validation.txt`.
