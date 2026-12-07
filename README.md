# Velvet Verb

Reverb cálida, suave y analógica con la misma interfaz minimalista de Velvet EQ (VST3 + AU para macOS).

## Cómo suena y qué tiene

- **Space:** Pre-delay, Size, Decay y Diffusion.
- **Tone:** Damping (más = más oscura y cálida), Low Cut y High Cut para limpiar la cola.
- **Character:** Mod (movimiento lento que quita lo metálico) y Drive (saturación suave dentro de la cola).
- **Stereo / Master:** Width, Mix y Output.
- Pantalla izquierda: cuánto tarda en apagarse la cola en graves, medios y agudos. Pantalla derecha: la curva de saturación de la cola, con un punto vivo.

## Compilar en GitHub

Igual que Velvet EQ, pero en un repositorio NUEVO (no mezclar con el del EQ):

1. Sube estos archivos sueltos: `CMakeLists.txt`, `VerbCore.h`, `PluginProcessor.h`, `PluginProcessor.cpp`, `PluginEditor.h`, `PluginEditor.cpp`, `VelvetLookAndFeel.h`, `README.md`.
2. Crea el archivo `.github/workflows/build.yml` (con el punto) y pega el contenido de `build.yml`.
3. En **Actions**, al terminar, descarga el artefacto **Velvet-Verb-mac**, copia el `.vst3` y el `.component` a `~/Library/Audio/Plug-Ins/VST3/` y `~/Library/Audio/Plug-Ins/Components/`, y quita el bloqueo con `xattr -cr`.
