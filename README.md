# RIDDIM·WUB

Synth VST3 monofónico para bajos riddim (140 BPM, seco y agresivo), hecho con JUCE y C++.

**Estado:** fase 1. Suena un oscilador wavetable con unison, un sub, ADSR y glide. La interfaz es
el editor genérico de JUCE. La interfaz final llega en la fase 4.

La arquitectura completa, las decisiones de rendimiento y el plan por fases están en
[`docs/ARQUITECTURA.md`](docs/ARQUITECTURA.md).

## Compilar

Requisitos: CMake 3.22 o más nuevo y un compilador de C++17 (Visual Studio 2022, Xcode o GCC/Clang).

```bash
git clone --recursive <url-del-repo>
cd riddim-wub

# Plugin (VST3 y Standalone)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
# El VST3 queda en build/RiddimWub_artefacts/Release/VST3/

# Solo las pruebas del núcleo DSP (no necesita JUCE)
cmake -S . -B build-tests -DRDW_BUILD_PLUGIN=OFF
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Si clonaste sin `--recursive`: `git submodule update --init`.

En Linux, JUCE necesita además las librerías de desarrollo de ALSA, X11, Xrandr, Xinerama,
Xcursor, FreeType y OpenGL.

## Integración continua

Cada push compila y prueba. Para publicar una versión:

```bash
git tag v0.1.0
git push origin v0.1.0
```

GitHub Actions compila para Windows y macOS y publica los .zip en *Releases*.

## Estructura

```
src/dsp/      núcleo de sonido en C++ puro (sin JUCE), con pruebas
src/plugin/   envoltorio JUCE: parámetros, MIDI, estado
tests/        pruebas del núcleo DSP
docs/         ficha técnica
external/     JUCE (submódulo, versión 8.0.12)
```

## Licencia

Por definir. JUCE 8 usa AGPLv3 o licencia comercial, así que hay que decidirlo antes de
publicar un .vst3. Ver la sección 12 de la ficha técnica.
