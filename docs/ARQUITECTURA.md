# RIDDIM·WUB — Ficha técnica

Synth VST3 monofónico para bajos riddim (140 BPM, seco y agresivo), hecho con JUCE y C++.
Toma ideas de flujo de Serum, de movimiento de Malström y de organización de Vital.
No usa código, wavetables ni samples de ninguno de ellos: todo se genera por código.

## 1. Cadena de señal

```
Osc A (wavetable) ─┐
Osc B (grain)     ─┼─► MIXER ─► Filtro 1 ─► Filtro 2 ─► Rack de efectos (10) ─► Master
Sub (seno)        ─┤     │                                   ▲
Ruido             ─┘     └── el Sub puede ir "Directo" ───────┘
```

- Monofónico, legato opcional, glide, retrigger por nota.
- El ADSR de amplitud está antes de los filtros.
- Cada fuente tiene su propio Nivel (en el oscilador) y además su fader en el Mixer general.
- El Pan vive solo en el Mixer. El Unison y la afinación viven solo en cada oscilador.

## 2. Pestañas de la interfaz

| Pestaña | Contenido |
|---|---|
| OSC | Osc A, Osc B, Sub y Ruido |
| MEZCLA | Mixer general y los dos filtros |
| EFECTOS | Rack de 10 efectos en cadena, reordenable |
| MOD | 3 LFOs, envolvente, Macros y lista de asignaciones |
| GLOBAL | Voz, afinación, salida, tempo, MIDI y rendimiento |

Siempre visible: barra superior (preset, pestañas, Master) y panel de modulación abajo
(excepto en MOD, que ya lo muestra completo).

## 3. Osciladores

- **Osc A (wavetable):** Posición, Warp 1, Warp 2, Nivel. Unison: Voces, Detune, Blend.
  Campos: OCT, SEMI, FINO, FASE, RAND, HP.
- **Osc B (grain):** Index, Motion, Warp, Nivel. Es una tabla precalculada, no granos en tiempo real.
- **Sub:** seno, triángulo o cuadrada. Nivel, octava y fase. Siempre mono y centrado.
- **Ruido:** blanco o rosa. Nivel y color.
- Las fases del unison y del sub se ajustan para que no se cancelen entre sí.

## 4. Filtros

- Filtro 1 y Filtro 2: FORM (formante), LP, HP, BP o COMB. En serie o en paralelo.
- Control vocal A-E-I-O-U con curva visible y dos puntos arrastrables (F1 y F2).

## 5. Efectos (rack en cadena, máximo 10)

1 Distorsión (Fold, Soft, Hard) · 2 OTT/Comp · 3 EQ · 4 Filtro · 5 Shift (Bode) ·
6 Chorus · 7 Flanger · 8 Phaser · 9 Delay (sync) · 10 Reverb.
Cada uno tiene ON/OFF. Un efecto apagado se salta por completo y no usa CPU.

## 6. Modulación

- **Fuentes (8):** LFO 1, LFO 2, LFO 3, ENV, Velocity, Mod wheel, Macro 1, Macro 2.
- Se arrastra la fuente sobre cualquier perilla. Máximo 2 fuentes por perilla.
- El anillo de la perilla muestra la cantidad y el color de la fuente.
- La modulación se suma por dentro. El DAW solo ve el valor base de cada parámetro.
- **Regla anti-bucles:** un LFO no puede modular a otro LFO. Solo un Macro puede mover un Rate.
- **LFO (estilo Serum):** Rate, modo TRIG/ENV/OFF, HZ/BPM, DOT, TRIP, divisiones 1/1 a 1/32,
  Rise, Delay, Smooth, Grid X/Y con Snap, formas dibujables, guardar y cargar formas.

## 7. Calidad de audio y rendimiento

Referencias: guía de CPU de Serum 2, guía de usuario de Vital, documentación de Malström.

| Decisión | Motivo |
|---|---|
| Sobremuestreo 2× por defecto (1×, 2×, 4×, 8×) | Serum recomienda 2× y Vital lo marca como recomendado. Al ser monofónico, cuesta poco |
| Se sobremuestrea solo lo no lineal (warp, drive de filtro, fold) | Reverb, delay y coro no generan aliasing |
| ADAA en el fold | Permite usar menos sobremuestreo |
| Tablas con una versión por rango de notas, calculadas al cargar | Evita aliasing sin gastar CPU en tiempo real |
| Interpolación cúbica (Catmull-Rom) y tablas de 4096 muestras, siempre | En las pruebas, el ruido inarmónico del peor caso bajó de -52 dB (lineal, 2048) a -78 dB. En un synth mono cuesta poco |
| Unison máximo 7 | Serum indica que 3 a 7 es suficiente |
| Más cuerpo con el efecto Chorus, no con más voces | El chorus se procesa una sola vez |
| Silencio sin costo: voz y colas de efectos por debajo de -90 dB no se procesan | Igual que las voces sin uso de Malström |
| Fuentes que se saltan los filtros (Sub directo) | Ahorra CPU y mantiene el sub limpio |
| Modulación por bloques pequeños con suavizado, solo el FM va muestra a muestra | Menos CPU sin ruido de escalones |
| Sobremuestreo IIR sin latencia en vivo, FIR de fase lineal en RENDER | Latencia cero al tocar |
| Un hilo para el sonido y otro para la interfaz | Igual que Serum. Repartir el sonido no ayuda a un synth mono |

Lo que no está verificado en fuentes públicas (se mide en las pruebas): el uso de SIMD para el unison.

## 8. Reglas del hilo de audio

1. Sin reservar memoria, sin bloqueos (mutex) y sin escribir logs.
2. Todo se reserva en `prepareToPlay`. Nada de `new`, `std::vector::push_back` ni `std::function`.
3. Los parámetros se leen como atómicos (`getRawParameterValue`).
4. Siempre `ScopedNoDenormals`. Salida protegida contra NaN e infinitos, con DC filter y limitador final.
5. Si el DAW no envía tempo, se usa 140 BPM.
6. Los IDs de parámetros nunca se renombran: rompería los proyectos guardados.
7. Los datos para dibujar (ondas, espectro) pasan a la interfaz por una cola sin bloqueo.
8. La interfaz solo se redibuja en la pestaña visible, a unos 30 fps.

## 9. Parámetros de la fase 1 (IDs estables)

| ID | Rango | Valor por defecto |
|---|---|---|
| `master` | 0 a 1 | 0.75 |
| `glide_ms` | 0 a 500 ms | 35 |
| `legato` | apagado o encendido | apagado |
| `oscA_pos` | 0 a 1 | 0.45 |
| `oscA_level` | 0 a 1 | 0.8 |
| `oscA_voices` | 1 a 7 | 3 |
| `oscA_detune` | 0 a 1 | 0.22 |
| `oscA_blend` | 0 a 1 | 0.7 |
| `sub_level` | 0 a 1 | 0.7 |
| `amp_attack_ms` | 0 a 200 ms | 0 |
| `amp_decay_ms` | 5 a 2000 ms | 120 |
| `amp_sustain` | 0 a 1 | 0.7 |
| `amp_release_ms` | 5 a 2000 ms | 40 |

## 10. Fases

1. **Esqueleto que suena:** un oscilador wavetable con unison, sub, ADSR, glide, mono. *(esta entrega)*
2. Cadena completa: Osc B, ruido, mixer, sobremuestreo y fold.
3. Filtros formantes y LFOs.
4. Modulación por arrastrar y soltar, interfaz con pestañas y presets.
5. Rack de efectos, compilación automática y release.

## 11. Pruebas

- Pruebas del núcleo DSP sin JUCE (`tests/`): NaN, aliasing medido con FFT (menos de -70 dB), tamaños de bloque, glide, ADSR.
- `pluginval` en nivel alto en la integración continua (se agrega en la fase 2).
- Bloques de 1 a 4096 muestras, frecuencias de 44.1 a 192 kHz, automatización extrema.
- Probar en Ableton, FL Studio y Reaper antes de cada release.

## 12. Licencia

JUCE 8 se distribuye bajo AGPLv3 o licencia comercial. Si publicas el .vst3 sin comprar la
licencia comercial, el código del plugin también debe ser abierto bajo AGPLv3.

## Estado de la fase 2
Hecho: Osc B, ruido con tono, sub de -1/-2 octavas, afinación (octava, semitonos, cents), fase inicial y fase aleatoria, mezclador con nivel, pan y mute por fuente (salida estéril en estéreo), pestaña MEZCLA.
Movido: el oversampling y el fold llegan con las primeras etapas no lineales (fase 3 y 5), porque ahora no hay nada que lo necesite y solo costaría CPU. pluginval entra en CI junto con ellos.

## Estado: fases 3–5 (completas)

- **Filtros**: 2 filtros (formante A-E-I-O-U, LP, HP, BP, peine), serie o paralelo, sub directo opcional.
- **Modulación**: 3 LFO con forma dibujable (64 puntos, sync BPM/Hz), ENV, Velocity, Mod wheel, 2 Macros. Máximo 2 fuentes por perilla; el Rate de un LFO solo lo mueven los Macros. Arrastrar y soltar sobre la perilla; clic derecho para cantidad/quitar.
- **Efectos (10)**: cada tarjeta tiene su gráfico (curva de distorsión, bandas del OTT en vivo, respuesta de EQ y filtro, repeticiones del delay...). OTT: 3 bandas LR4 (88 Hz y 1 kHz), compresión hacia arriba y abajo con rodilla suave y ganancia suavizada en dB; controles Amount, Up, Down, Time, Mezcla y Salida.
- **Presets**: 7 de fábrica + usuario en `RiddimWub/Presets/*.rdwpreset`.
- **Sin sobremuestreo**: se usa ADAA (tanh, fold, clip). Limitación conocida: Warp Bend/Sync deja algo de aliasing en notas muy agudas (~-29 dB).
- 8 tablas de ondas por oscilador (Growl, Saw→Square, Vocal, Metal, PWM, Screech, Fold, Sine→Saw), 16 cuadros con crossfade y mipmaps por cuadro (como Serum). Selector con menú y flechas; cambio de tabla con fundido de 5 ms. Sin importar tablas propias todavía. Pan solo en el mezclador.
- IDs de parámetros estables (versión 1); no renombrar.

## Ronda de mejoras (diciembre)

- Los filtros están en la pestaña OSC, con curva de respuesta y punto arrastrable; MEZCLA tiene el mezclador y un monitor (osciloscopio + espectro).
- LFO visible: punto en vivo sobre la forma, valor en %, lista de destinos, traza de los últimos 4 s y vista previa animada cuando no hay nota.
- Botón ▶ NOTA para probar el sonido sin teclado MIDI.
- 22 presets de fábrica.

## Ronda de diciembre (2): OTT estilo Serum/Xfer, unison estéreo, limitador
- LFO: el proceso (punto, medidor, traza) solo se muestra mientras suena una nota (`noteActive`); en reposo todo queda quieto.
- OTT rehecho: cruces LR4 en 88.3 Hz y 2.5 kHz, detección RMS enlazada, rodilla suave de 6 dB, compresión hacia abajo (hasta 66:1) y hacia arriba (hasta 4:1) con suelo de ruido, ataque/release en dB por banda, ganancia de salida por banda. Controles como el compresor de Serum: Umbral, Ataque, Release, Ganancia, Multibanda (MB) y Mezcla, más Depth/Up/Down de OTT. Parámetros nuevos (al final de la tabla): `fx_ott_thresh`, `fx_ott_atk`, `fx_ott_rel`, `fx_ott_multi`.
- Unison estéreo: cada voz tiene su posición (graves a la izquierda, agudos a la derecha) según `oscA_stereo` / `oscB_stereo`; el Sub queda en el centro.
- Limitador de salida (techo 0.95, ataque inmediato, release 90 ms) y +4 dB de ganancia interna.
- LFO por puntos (estilo Serum/Vital): cada forma es una lista de puntos {x, y, k} (`ShapeNode`); se rasteriza a la tabla de 64 valores que lee el DSP. Doble clic añade/borra puntos, el círculo del medio de cada tramo curva (exponente k), clic derecho abre menú, LÁPIZ conserva el dibujo a mano. Los puntos se guardan en el estado (`rdw_nodes1..3`); si faltan (proyectos viejos) se deducen de la tabla.
- Corrección: la vista 3D de la tabla de ondas dejaba de actualizarse al cambiar de tabla (el temporizador se detenía en visibilityChanged); ahora corre siempre. El knob Estéreo no se colocaba en el panel de osciladores.
- 16 tablas de ondas (nuevas: Basico, Peine, FM 1:1, Filtro resonante, Clarinete, Growl doble formante, Aleatoria, Organo).
- OTT: cruces movibles (`fx_ott_xlow` 40–400 Hz, `fx_ott_xhigh` 800–9000 Hz) arrastrando las líneas del gráfico; muestra nivel y ganancia por banda solo cuando suena.
- OTT (3.ª versión): medido con una sierra de 55 Hz, la versión anterior cambiaba el nivel solo entre -5.6 y +4.8 dB en un rango de entrada de 44 dB (casi transparente: zona muerta de 14 dB entre las dos compresiones, Depth escalaba la ganancia y el makeup era mínimo). Ahora sigue lo publicado del preset de Ableton: un solo umbral por banda para las dos compresiones, entrada +5.2 dB, ganancias de salida +10.3 / +5.7 / +10.3 dB, ataque 1 ms y release 50 ms, Depth = seco/mojado. Mismo experimento: la salida queda en un rango de ~5 dB (de -22 a -17 dB) para entradas de -50 a -6 dB. Parámetro nuevo: `fx_ott_in`. Nota: el OTT original es de código cerrado; los valores son los publicados por terceros (edmprod, Rui-727/OTT).
- LFO: los tres arrancan con forma de triángulo (como el LFO inicial de Vital) y un LFO o fuente sin destinos no se anima (ni el visor ni la barra de la ficha); `sourceUsed(src)` en el procesador.
- LFO anclado (botón ANCH, `lfoN_anchor`, por defecto activo): con BPM y el DAW reproduciendo, la fase del LFO es la posición musical (ppq / duración del ciclo) y las notas no la reinician; sin DAW parado se comporta como antes (reinicio con cada nota). Medido: el periodo del LFO ya era exacto (0.21427 s para 1/8 a 140 BPM); el desajuste venía de reiniciar la fase con notas fuera de rejilla.
- Sub con 8 formas (`sub_shape`, `SubWave.h`): seno, triángulo, sierra, cuadrada, pulso 25 %, medio seno, cuadrada suave, seno + octava (polyBLEP en las que tienen saltos).

## Tablas de onda 16-27 y RBass del Sub

- **Tablas 16-27** (sync duro, sync cuadrada, triángulo plegado, saw saturada, saw torcida, escalera, doble pulso, ring mod, FM 1:2, triángulo asimétrico, seno torcido, saw FM): a diferencia de las 0-15, que se definen por armónicos, se definen como forma de onda real (`WavetableBank::wave`), se muestrean a 16384 puntos y una FFT las pasa a armónicos para construir los mipmaps.
- **RBass del Sub** (`src/dsp/SubBass.h`): idea del RBass/MaxxBass de Waves (fundamental perdida). Cruce LR4 en Freq; de la zona baja se generan armónicos con tanh + valor absoluto normalizados por la envolvente; se filtran por encima de Freq y se suman con Intensidad. Original mantiene o quita el grave original; Salida es la ganancia final con limitación suave. Va justo después de la forma del Sub, así que también actúa con SUB LIMPIO.
