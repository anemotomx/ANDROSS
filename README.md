# ANDROSS

**Un control táctil para tu música en casa** · M5Stack Tab5 · Music Assistant · ESP32-P4

Creado por **[ANEMOTO Studio · @anemotomx](https://github.com/anemotomx)**

![Interfaz de ANDROSS con siete álbumes, buscador y controles de reproducción](docs/library.svg)

*Ilustración de la interfaz con títulos ficticios.*

## Buscar un disco mientras suena otro

La portada, el volumen y los controles de reproducción permanecen a la izquierda. A la derecha puedes buscar por artista, abrir un álbum o recorrer la colección por portadas. La Tab5 mantiene un índice local para responder mientras escribes. Al elegir una canción, **Music Assistant** envía el audio desde tu servidor a la bocina que seleccionaste.

- Siete filas por página, búsqueda sin acentos y discografía por artista.
- Visualizadores de casete, CD y Prisma, con opción de pantalla completa.
- Cuatro barras de batería y aviso rojo al 10 %.
- Selección de bocinas desde el engrane. Reconexión y ecualizador opcionales para una Sonos Move compatible.

El firmware parte de ANDROSS v8. La interfaz está en español. La edición pública incluye una demo sin conexión y un generador para tu propia biblioteca de archivos locales.

## Probar la demo

Necesitas Python 3.10 o posterior, Pillow, Arduino CLI y una M5Stack Tab5. La compilación de referencia utiliza la placa ESP32-P4 revisión 1.3 con flash de 16 MB. Los ejemplos usan PowerShell.

```powershell
git clone https://github.com/anemotomx/ANDROSS.git
cd ANDROSS
python -m pip install -r requirements.txt
python tools/prepare.py
```

La demo genera 64 pistas ficticias, ocho álbumes, cuatro artistas y una lista. Puedes explorar el índice y probar el teclado. La radio Wi-Fi queda apagada y la demo no reproduce audio. Si el generador no encuentra una fuente compatible, añade `--font` con la ruta a una fuente TrueType latina de tu equipo.

### Preparar Arduino CLI

```powershell
$index = 'https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json'
arduino-cli core update-index --additional-urls $index
arduino-cli core install m5stack:esp32@3.3.10 --additional-urls $index
arduino-cli lib install M5GFX@0.3.1 M5Unified@0.3.1 ArduinoJson@7.4.3
```

### Compilar y cargar

```powershell
$board = 'm5stack:esp32:m5stack_tab5:PSRAM=enabled,ChipVariant=prev3,PartitionScheme=default,CDCOnBoot=cdc,USBMode=hwcdc'
$sketch = 'build/demo/Andross'
arduino-cli compile --fqbn $board --output-dir build/bin-demo $sketch
arduino-cli board list
```

La siguiente orden reemplaza el firmware de la placa. Guarda una copia del programa anterior y confirma el modelo y el puerto de tu Tab5 antes de cargar.

```powershell
$port = Read-Host 'Puerto USB de la Tab5'
arduino-cli upload --fqbn $board --input-dir build/bin-demo -p $port $sketch
```

## Conectar tu biblioteca

Esta versión está pensada para Music Assistant 2.10.16, una sola fuente activa de archivos locales (`filesystem_local`) y una biblioteca de pistas disponibles en esa fuente. Configura la fuente y tus bocinas en el servidor y espera a que termine de indexar.

1. En una red privada de confianza, ejecuta el generador. Te pedirá una cuenta local de Music Assistant. Usa una cuenta de usuario con acceso a tu biblioteca y reproductores. Añade `--move` si quieres elegir una Sonos Move para el ecualizador y la reconexión.

```powershell
$server = Read-Host 'IPv4 local de Music Assistant'
python tools/prepare.py --server $server
```

2. Con las variables `$board` y `$port` definidas arriba, compila y carga la versión local. Verifica que la generación y la compilación terminen correctamente antes de continuar.

```powershell
$sketch = 'build/local/Andross'
arduino-cli compile --fqbn $board --output-dir build/bin-local $sketch
arduino-cli upload --fqbn $board --input-dir build/bin-local -p $port $sketch
```

3. Abre **Engrane → Ajustes** en la Tab5. Configura el Wi-Fi de 2.4 GHz, espera la detección del servidor e inicia sesión en Music Assistant. Elige la salida en **Engrane → Bocina**.

Si cambia el número de pistas, la Tab5 puede consultar el servidor al navegar. Vuelve a generar y cargar el índice para incorporar cambios de etiquetas, archivos, listas o rutas a la búsqueda local. El tamaño disponible en la memoria flash limita la colección. Las listas provienen de Music Assistant.

## Privacidad y límites

- El generador se comunica por HTTP local en el puerto 8095. El tráfico viaja sin cifrar. Úsalo solo en una red de confianza. Mantén el servidor fuera de internet.
- El generador solicita la contraseña en la terminal y cierra su sesión al terminar. La Tab5 guarda su propia sesión y la configuración Wi-Fi en memoria persistente. **Desvincular** quita la sesión de Music Assistant, pero conserva el Wi-Fi.
- Los archivos de `build/local` y el firmware personalizado contienen metadatos, rutas e identificadores de tu instalación. Mantenlos privados. Evita publicar binarios, capturas de tu colección o registros de conexión.
- El ecualizador depende de los controles locales de la bocina y afecta a sus demás fuentes. El audio se reproduce en la salida de Music Assistant.

## Desarrollo

El [firmware](firmware/Andross/main.cpp) separa las operaciones de red del dibujo y reutiliza regiones de pantalla al cambiar de pestaña. El [generador](tools/prepare.py) prepara los archivos de Arduino en `build/`. El [índice](tools/indexer.py) conserva las relaciones entre artistas, discos y canciones. Las tablas de glifos se generan con una fuente instalada localmente.

Para probar la demo, la validación de configuración y la lectura de metadatos simulados, ejecuta lo siguiente sin conectar la placa.

```powershell
python -m unittest discover -s tests -v
```

## Créditos

**Concepto, diseño de interacción y dirección del proyecto** · [ANEMOTO Studio (@anemotomx)](https://github.com/anemotomx)

Desarrollo de firmware con asistencia de Codex. Proyecto independiente. Music Assistant, M5Stack y Sonos son proyectos o marcas de sus respectivos titulares.
