# FL HEAT — papielguapo

FL HEAT para Windows, VST3 de 64 bits y aplicación independiente. Dos motores, dos skins y enlace global entre instancias.

## HEAT y Harmonix

Selecciona el motor con **clic derecho → ENGINE → HEAT / Harmonix**. Los dos conservan los controles **Drive** y **Tone**.

- **HEAT:** motor Ocelot existente con su comportamiento de Drive y Tone.
- **Harmonix:** banco de polinomios de Chebyshev. Drive a la derecha aumenta los órdenes **2, 4, 6…16**; a la izquierda, **3, 5, 7…17**. El centro no añade armónicos. Primero aparece solo el 2.º o el 3.º. Cada tramo adicional de 1,25 unidades de Drive incorpora otro orden de la familia, con una entrada suave: 4.º/5.º a partir de 1,25; 6.º/7.º a partir de 2,5; y así hasta 16.º/17.º a partir de 8,75. Al seguir girando, los órdenes ya presentes ganan cuerpo. A Drive máximo, los pesos del banco descienden aproximadamente 6 dB por orden seleccionado antes del filtrado Tone.
- **Tone en Harmonix:** reutiliza los coeficientes y las recurrencias de preénfasis y posténfasis de HEAT a intensidad de referencia fija, aplicados al banco armónico. Así Drive aumenta la intensidad sin caídas intermedias por cancelación.
- No se genera ruido, oscilación ni dither. El silencio digital permanece en cero. Se elimina DC del banco par y se suavizan los cambios de controles y motor.
- Los polinomios se normalizan mediante un detector de pico con retención y se escalan al nivel de entrada. La salida puede superar 0 dBFS al sumar armónicos: deja margen en el mezclador.

La separación en armónicos puros de Chebyshev se cumple para una senoide normalizada de referencia. Con música, señales compuestas o niveles cambiantes también hay intermodulación y seguimiento de envolvente; no se promete separación espectral absoluta. Consulta la [referencia matemática de Chebyshev en Csound](https://csound.com/docs/manual/chebyshevpoly.html).

El sobremuestreo **1x / 2x / 4x / 8x** se elige con clic derecho. **4x** es el valor inicial; **8x** ofrece mayor rechazo de aliasing para Harmonix. 1x no filtra los armónicos que rebasan Nyquist.

## Dos skins

- **Brushed Metal:** metal cepillado fotográfico, perillas metálicas móviles, botones con relieve, sombras y tornillos. Distribución vertical similar a Pro Tools.
- **Pro Tools:** tira clásica con controles biselados.

Las dos muestran el mismo medidor continuo de luz, con halo y reflejo de cristal, para la actividad armónica, que crece **desde el centro hacia ambos extremos**. Es azul con Drive negativo y ámbar con Drive positivo; no es un medidor de nivel de salida.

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

Se cachean los coeficientes cuando los controles están quietos; Harmonix ejecuta únicamente su motor y los polinomios de la familia activa. El medidor actualiza su franja a 30 Hz sin repintar toda la skin.

En la prueba local, a 48 kHz, estéreo, bloques de 256 y 4x, la CPU bajó **27–30 % en HEAT** y **67–79 % en Harmonix** frente a la misma compilación previa a la optimización. Son medidas con controles quietos, sin interfaz; el resultado depende del equipo y de la automatización. HEAT conservó los 12 renders de referencia idénticos; la diferencia máxima de los 12 renders de Harmonix fue de −150,5 dBFS. Véase `Tests/cpu-validation.txt`.

Para repetir la medición:

```powershell
build/FLHeatChecks_artefacts/Release/FLHeatChecks.exe C:/Temp/FLHeatChecks --benchmark C:/Temp/cpu.csv
```

La compilación entregada usa Release y `-DFLHEAT_ENABLE_LTO=OFF` para facilitar iteraciones. LTO puede activarse para evaluar su efecto en el equipo de destino; permanece activado por defecto al configurar un proyecto nuevo.
