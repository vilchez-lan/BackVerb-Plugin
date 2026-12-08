# BackVerb

Procesador de reverberación invertida, modulación rítmica y transiciones vocales en formato VST3 y Standalone para Windows.

## Descripción

BackVerb está diseñado para agilizar la creación de transiciones vocales, barridos inversos y efectos rítmicos directamente dentro del flujo de trabajo del DAW. Combina procesamiento en tiempo real sincronizado al tempo con herramientas integradas de captura, recorte visual y exportación directa por arrastrar y soltar.

## Características

- **Sincronización al Tempo:** Cálculo automático de la ventana de transición según el BPM del proyecto (`1/2`, `1 BAR`, `2 BARS`, `4 BARS`).
- **Grabación Interna (`REC`):** Captura estéreo de hasta 30 segundos de la señal entrante sin bloquear el hilo de audio.
- **Importación de Audio (`LOAD` / Drag & Drop):** Soporte para archivos `.wav`, `.aif`, `.aiff`, `.mp3` y `.flac` con conversión automática de frecuencia de muestreo.
- **Edición y Recorte Visual:** Marcadores de inicio y fin sobre la forma de onda con previsualización en tiempo real del procesamiento.
- **Exportación Directa (`DRAG WAV`):** Renderizado en formato WAV de 24 bits con función de arrastrar y soltar hacia la pista del DAW.
- **Personalización Visual:** Incluye el tema Street Lime por defecto y un selector integrado de paletas y color personalizado en la cabecera.

## Controles

- **DECAY:** Define la duración y densidad de la cola de reverberación antes de la inversión.
- **SWELL:** Ajusta la curvatura exponencial de entrada antes del punto de impacto.
- **FILTER:** Filtro paso bajo resonante para modelar el contenido armónico de la transición.
- **MIX:** Balance de potencia constante (*equal-power*) entre la señal original y la procesada.
- **BYPASS:** Desactiva el procesamiento mediante un fundido cruzado suave sin artefactos.

## Instalación (Windows VST3)

1. Accede a la pestaña **Actions** en la barra superior de este repositorio.
2. Selecciona la compilación más reciente marcada como completada.
3. En la sección **Artifacts**, descarga el paquete **`BackVerb-Windows-VST3`**.
4. Extrae el archivo `.zip` y copia la carpeta **`BackVerb.vst3`** en el directorio estándar de plugins del sistema:
   ```text
   C:\Program Files\Common Files\VST3
   ```
5. Abre tu DAW, ejecuta una búsqueda de nuevos plugins (*Scan for new plugins*) y carga **BackVerb** en un canal de audio.

## Especificaciones Técnicas

- **Lenguaje:** C++17
- **Framework:** JUCE 8
- **Sistema de Construcción:** CMake
- **Arquitectura:** Windows x64 (VST3 / Standalone)
- **Integración Continua:** Compilación automatizada mediante GitHub Actions en cada actualización de la rama `main`.
-
