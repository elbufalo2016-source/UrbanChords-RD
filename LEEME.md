# Urban Chords Pro 0.2

## Instalar herramientas (una vez)
- Windows: Visual Studio 2022 ("Desarrollo para el escritorio con C++"), CMake y Git.
- Mac: Xcode, CMake y Git.

## Compilar (en esta carpeta)
    cmake -B build
    cmake --build build --config Release

La primera vez descarga JUCE y tarda más. Revisa la licencia de JUCE antes de vender el plugin.

## Instalar (desde build/UrbanChordsPro_artefacts)
- Windows: copia "Urban Chords Pro.vst3" a C:\Program Files\Common Files\VST3
- Mac: copia el .vst3 a /Library/Audio/Plug-Ins/VST3 y el .component a /Library/Audio/Plug-Ins/Components

En FL Studio: Options > Manage plugins > Find installed plugins.
