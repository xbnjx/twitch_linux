# Twitch Linux

[🇪🇸 Español](#español) | [🇬🇧 English](#english)

---

<a id="español"></a>
<details open>
<summary><strong>🇪🇸 Español</strong></summary>

Cliente nativo y ultraligero de Twitch para Linux (`x86_64` y `x86`), escrito en C11 y diseñado para consumir una cantidad mínima de RAM y CPU.

## Características
- **Interfaz nativa y responsiva**: Se adapta automáticamente a cualquier resolución de ventana (`1280x720`, `1920x1080`, pantalla completa, etc.).
- **Control 100% táctil y con ratón**: Navegación por pestañas, scroll por arrastre directo sobre el contenido o en la barra lateral, rueda del ratón, cambio de página por deslizamiento horizontal en VODs/Clips, buscador por teclado y reproductor con barra de tiempo arrastrable.
- **Compatibilidad universal**: Compilado con `-march=x86-64` (64 bits) y `-march=i686` (32 bits) para funcionar en cualquier procesador Intel (Celeron, Pentium, Core) y AMD.
- **Calidades de video**: `144p`, `240p`, `360p`, `480p`, `720p` y `1080p` (incluyendo `720p60` y `1080p60`) en directos, VODs y clips.
- **Detección automática de decodificación**: Detecta el hardware real en `/sys/class/drm/card*/device/vendor` y `/dev/dri/renderD128` (`VA-API AMD`, `VA-API Intel`, `VDPAU NVIDIA`, `Auto HW` y `CPU Software`).
- **Inicio de sesión**: Código QR (`twitch.tv/activate`) y botón directo **Abrir en navegador** (`xdg-open`).
- **Icono integrado**: Incluye icono propio (`twitch-linux.png`) en el menú de aplicaciones, instaladores y barra de tareas.
- **Configuración persistente**: Guarda sesión y preferencias en `~/.config/twitch-linux/`.
- **Selector de idioma de interfaz**: Inglés (`English`) por defecto, con 16 idiomas en orden alfabético mostrados en su propio idioma para fácil identificación (`Bahasa Indonesia`, `Deutsch`, `English`, `Español`, `Français`, `Italiano`, `Português`, `Русский`, `العربية`, `اردو`, `हिन्दी`, `বাংলা`, `日本語`, `简体中文`, `繁體中文`, `한국어`).

---

## Dependencias

### 1. Dependencias de ejecución (Autocontenido)
Todos los paquetes generados (`.deb`, `.rpm` y `.AppImage` en 64 y 32 bits) **incluyen sus propias librerías y plugins de reproducción dentro del paquete** (`SDL2`, `libcurl`, `FreeType`, `libpng`, `libturbojpeg`, `LibVLC`, plugins VLC con `avcodec`/HLS/HTTPS/audio y drivers `VA-API` Intel `iHD`/`i965`), por lo que **no necesitas instalar VLC ni librerías adicionales** en el sistema destino.

Las dependencias empaquetadas se guardan dentro del proyecto en:
- `deps/x86_64/` (64 bits)
- `deps/x86/` (32 bits)
- `deps/common/` (certificados CA)

Si necesitas regenerarlas o actualizarlas (sin `sudo`):
```bash
python3 packaging/fetch_deps.py all
```

### 2. Dependencias de compilación y empaquetado (Build)
No requiere paquetes `-dev` de SDL2, cURL, FreeType, libpng, libjpeg ni LibVLC gracias a la carga dinámica (`dlopen`), pero sí las herramientas base:
- `cmake` (>= 3.16)
- `gcc` / `g++` (soporte C11)
- `make`
- `python3`, `dpkg-deb` (para descargar/empaquetar dependencias y generar `.deb`)
- `rpmbuild` (para generar `.rpm`)
- `appimagetool` (para generar `.AppImage`)
- Para compilar en **32 bits (`x86`)**: `gcc-multilib` y `libc6-dev-i386`

---

## Tutorial de Instalación

### Opción A: Paquete `.deb` (Debian, Ubuntu, Linux Mint, Pop!_OS)
- **64 bits (`amd64`)**:
  ```bash
  sudo dpkg -i dist/twitch-linux_1.1.0_amd64.deb
  ```
- **32 bits (`i386`)**:
  ```bash
  sudo dpkg -i dist/twitch-linux_1.1.0_i386.deb
  ```
Ejecutar con `twitch-linux` o desde el menú de aplicaciones.

### Opción B: Paquete `.rpm` (Fedora, openSUSE, RHEL)
No requiere RPM Fusion ni instalar VLC aparte:
- **64 bits (`x86_64`)**:
  ```bash
  sudo rpm -Uvh ./dist/twitch-linux-1.1.0-1.x86_64.rpm
  ```
- **32 bits (`i386`)**:
  ```bash
  sudo rpm -Uvh ./dist/twitch-linux-1.1.0-1.i386.rpm
  ```

### Opción C: AppImage Universal (cualquier distro Linux)
- **64 bits (`x86_64`)**:
  ```bash
  chmod +x dist/twitch-linux-1.1.0-x86_64.AppImage
  ./dist/twitch-linux-1.1.0-x86_64.AppImage
  ```
- **32 bits (`x86`)**:
  ```bash
  chmod +x dist/twitch-linux-1.1.0-x86.AppImage
  ./dist/twitch-linux-1.1.0-x86.AppImage
  ```

---

## Compilación desde el código fuente

### 64 bits (`x86_64`)
```bash
cmake -B build-x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86_64 -j$(nproc)
./build-x86_64/twitch_linux
```

### 32 bits (`x86` / `i386`)
Requiere `gcc-multilib` y `libc6-dev-i386`:
```bash
cmake -B build-x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_32BIT=ON
cmake --build build-x86 -j$(nproc)
```

### Generar los 6 paquetes (`.deb`, `.rpm`, `.AppImage` en 64 y 32 bits)
```bash
./packaging/build_packages.sh x86_64
./packaging/build_packages.sh x86
```

---

## Estructura del Proyecto
```text
├── assets/
│   ├── fonts/          # Fuentes TTF
│   └── icons/          # Icono de la app (twitch-linux.png) y logo (twitch.png)
├── deps/
│   ├── x86_64/         # Librerías, plugins VLC y VA-API Intel autocontenidos (64 bits)
│   ├── x86/            # Librerías, plugins VLC y VA-API Intel autocontenidos (32 bits)
│   └── common/         # Certificados CA para HTTPS
├── external/
│   ├── jansson/        # Parser JSON en C
│   └── webp/           # Decodificador WebP
├── packaging/
│   ├── fetch_deps.py   # Descarga y empaqueta dependencias (64 y 32 bits)
│   └── build_packages.sh
├── src/
│   ├── media/          # Soporte HLS y streams remotos
│   ├── platform/       # Capa nativa Linux (SDL2, FreeType2, libcurl, LibVLC, libpng, libjpeg)
│   ├── twitch/         # API y autenticación OAuth de Twitch
│   └── ui/             # Pantallas, vistas, textos y reproductor
├── CMakeLists.txt
├── LICENSE
├── README.md
└── THIRD_PARTY_NOTICES.md
```

## Controles
- **Ratón**: Clic para navegar, reproducir, pausar, cambiar calidad y ajustar la línea de tiempo; rueda o barra lateral derecha para desplazarse.
- **`F11`**: Alternar pantalla completa (también disponible mediante botón en el reproductor; se desactiva automáticamente al salir del reproductor).
- **Teclado**: Solo activo al escribir en el cuadro de búsqueda (`Enter` confirma, `Esc` cancela).

## Solución de problemas

### 1. Error `"No se pudo reproducir el contenido"` en equipos antiguos o sin aceleración HW
- Si tu GPU integrada (por ejemplo, Intel Celeron/Pentium antiguos) no soporta el códec del stream por hardware, abre **Ajustes → Decodificación de video** y cámbialo a **`CPU (Software)`**.
- Gracias a que los paquetes incluyen sus propias librerías y plugins de VLC (`deps/`), no necesitas instalar `vlc`, `vlc-plugin-base` ni `intel-media-va-driver` en el sistema.

### 2. Errores al ejecutar el `.AppImage` (`dlopen(): error loading libfuse.so.2`)
- Algunas distros modernas (como Ubuntu 22.04+/24.04+) no traen `libfuse2` preinstalado. Puedes ejecutar el AppImage extrayéndolo automáticamente sin FUSE:
  ```bash
  ./dist/twitch-linux-1.1.0-x86_64.AppImage --appimage-extract-and-run
  ```
  O instalar FUSE2 (`sudo apt install libfuse2t64` / `sudo apt install libfuse2` en Ubuntu/Debian, o `sudo dnf install fuse fuse-libs` en Fedora).

### 3. El botón "Abrir en navegador" no abre el navegador
- El binario utiliza `xdg-open` del sistema para abrir `twitch.tv/activate` en tu navegador predeterminado. Si tu distribución mínima no lo incluye, instala `xdg-utils`.

### 4. Requisito mínimo de `glibc`
- Los binarios compilados en este entorno enlazan contra símbolos de hasta `GLIBC_2.34` (compatible con Ubuntu 22.04+, Debian 12+, Fedora 35+, etc.). Si necesitas compatibilidad con sistemas más antiguos, compila en una máquina o contenedor con la versión de `glibc` objetivo.

---

## Licencia
Licenciado bajo **GNU GPL-3.0-only**. Consulta [LICENSE](LICENSE) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

</details>

---

<a id="english"></a>
<details>
<summary><strong>🇬🇧 English</strong></summary>

Native, ultra-lightweight Twitch client for Linux (`x86_64` and `x86`), written in C11 and designed to use minimal RAM and CPU.

## Features
- **Native, responsive interface**: Automatically adapts to any window resolution (`1280x720`, `1920x1080`, fullscreen, etc.).
- **100% touch and mouse control**: Tab navigation, drag-to-scroll on content or the scrollbar, mouse wheel, horizontal swipe pagination on VODs/Clips, keyboard search, and player with draggable timeline bar.
- **Universal compatibility**: Compiled with `-march=x86-64` (64-bit) and `-march=i686` (32-bit) to run on any Intel (Celeron, Pentium, Core) or AMD processor.
- **Video qualities**: `144p`, `240p`, `360p`, `480p`, `720p`, and `1080p` (including `720p60` and `1080p60`) for live streams, VODs, and clips.
- **Automatic decoding detection**: Detects real hardware via `/sys/class/drm/card*/device/vendor` and `/dev/dri/renderD128` (`VA-API AMD`, `VA-API Intel`, `VDPAU NVIDIA`, `Auto HW`, and `CPU Software`).
- **Sign in**: QR code (`twitch.tv/activate`) and direct **Open in Browser** (`xdg-open`) button.
- **Integrated icon**: Includes its own icon (`twitch-linux.png`) for application menus, installers, and the taskbar.
- **Persistent settings**: Saves session and preferences in `~/.config/twitch-linux/`.
- **Interface language selector**: English (`English`) by default, with 16 languages in alphabetical order displayed in their own language for easy identification (`Bahasa Indonesia`, `Deutsch`, `English`, `Español`, `Français`, `Italiano`, `Português`, `Русский`, `العربية`, `اردو`, `हिन्दी`, `বাংলা`, `日本語`, `简体中文`, `繁體中文`, `한국어`).

---

## Dependencies

### 1. Runtime dependencies (Self-contained)
All generated packages (`.deb`, `.rpm`, and `.AppImage` in 64-bit and 32-bit) **bundle their own playback libraries and plugins inside the package** (`SDL2`, `libcurl`, `FreeType`, `libpng`, `libturbojpeg`, `LibVLC`, VLC plugins with `avcodec`/HLS/HTTPS/audio, and Intel `VA-API` drivers `iHD`/`i965`), so **you do not need to install VLC or extra libraries** on the target system.

Bundled dependencies are stored inside the project under:
- `deps/x86_64/` (64-bit)
- `deps/x86/` (32-bit)
- `deps/common/` (CA certificates)

If you need to regenerate or update them (without `sudo`):
```bash
python3 packaging/fetch_deps.py all
```

### 2. Build and packaging dependencies
No `-dev` packages are required for SDL2, cURL, FreeType, libpng, libjpeg, or LibVLC thanks to dynamic loading (`dlopen`), only the base toolchain:
- `cmake` (>= 3.16)
- `gcc` / `g++` (C11 support)
- `make`
- `python3`, `dpkg-deb` (to download/bundle dependencies and build `.deb`)
- `rpmbuild` (to build `.rpm`)
- `appimagetool` (to build `.AppImage`)
- For **32-bit (`x86`)** builds: `gcc-multilib` and `libc6-dev-i386`

---

## Installation Guide

### Option A: `.deb` package (Debian, Ubuntu, Linux Mint, Pop!_OS)
- **64-bit (`amd64`)**:
  ```bash
  sudo dpkg -i dist/twitch-linux_1.1.0_amd64.deb
  ```
- **32-bit (`i386`)**:
  ```bash
  sudo dpkg -i dist/twitch-linux_1.1.0_i386.deb
  ```
Run with `twitch-linux` or from your application menu.

### Option B: `.rpm` package (Fedora, openSUSE, RHEL)
Does not require RPM Fusion or installing VLC separately:
- **64-bit (`x86_64`)**:
  ```bash
  sudo rpm -Uvh ./dist/twitch-linux-1.1.0-1.x86_64.rpm
  ```
- **32-bit (`i386`)**:
  ```bash
  sudo rpm -Uvh ./dist/twitch-linux-1.1.0-1.i386.rpm
  ```

### Option C: Universal AppImage (any Linux distro)
- **64-bit (`x86_64`)**:
  ```bash
  chmod +x dist/twitch-linux-1.1.0-x86_64.AppImage
  ./dist/twitch-linux-1.1.0-x86_64.AppImage
  ```
- **32-bit (`x86`)**:
  ```bash
  chmod +x dist/twitch-linux-1.1.0-x86.AppImage
  ./dist/twitch-linux-1.1.0-x86.AppImage
  ```

---

## Building from Source

### 64-bit (`x86_64`)
```bash
cmake -B build-x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86_64 -j$(nproc)
./build-x86_64/twitch_linux
```

### 32-bit (`x86` / `i386`)
Requires `gcc-multilib` and `libc6-dev-i386`:
```bash
cmake -B build-x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_32BIT=ON
cmake --build build-x86 -j$(nproc)
```

### Generate all 6 packages (`.deb`, `.rpm`, `.AppImage` for 64-bit and 32-bit)
```bash
./packaging/build_packages.sh x86_64
./packaging/build_packages.sh x86
```

---

## Project Structure
```text
├── assets/
│   ├── fonts/          # TTF fonts
│   └── icons/          # App icon (twitch-linux.png) and logo (twitch.png)
├── deps/
│   ├── x86_64/         # Self-contained libraries, VLC plugins, and Intel VA-API (64-bit)
│   ├── x86/            # Self-contained libraries, VLC plugins, and Intel VA-API (32-bit)
│   └── common/         # CA certificates for HTTPS
├── external/
│   ├── jansson/        # JSON parser in C
│   └── webp/           # WebP decoder
├── packaging/
│   ├── fetch_deps.py   # Downloads and bundles dependencies (64-bit and 32-bit)
│   └── build_packages.sh
├── src/
│   ├── media/          # HLS and remote stream support
│   ├── platform/       # Native Linux layer (SDL2, FreeType2, libcurl, LibVLC, libpng, libjpeg)
│   ├── twitch/         # Twitch API and OAuth authentication
│   └── ui/             # Screens, views, localization, and player
├── CMakeLists.txt
├── LICENSE
├── README.md
└── THIRD_PARTY_NOTICES.md
```

## Controls
- **Mouse**: Click to navigate, play, pause, change quality, and seek along the timeline; mouse wheel or right scrollbar to scroll.
- **`F11`**: Toggle fullscreen (also available via the player button; automatically exits fullscreen when leaving the player).
- **Keyboard**: Active only when typing in the search box (`Enter` confirms, `Esc` cancels).

## Troubleshooting

### 1. `"Could not play content"` error on older hardware or without HW acceleration
- If your integrated GPU (e.g., older Intel Celeron/Pentium) does not support hardware decoding for the stream codec, open **Settings → Video Decoding** and switch it to **`CPU (Software)`**.
- Because the packages bundle their own VLC libraries and plugins (`deps/`), you do not need to install `vlc`, `vlc-plugin-base`, or `intel-media-va-driver` on your system.

### 2. Errors running the `.AppImage` (`dlopen(): error loading libfuse.so.2`)
- Some modern distros (such as Ubuntu 22.04+/24.04+) do not preinstall `libfuse2`. You can run the AppImage by auto-extracting it without FUSE:
  ```bash
  ./dist/twitch-linux-1.1.0-x86_64.AppImage --appimage-extract-and-run
  ```
  Or install FUSE2 (`sudo apt install libfuse2t64` / `sudo apt install libfuse2` on Ubuntu/Debian, or `sudo dnf install fuse fuse-libs` on Fedora).

### 3. The "Open in Browser" button does not open the browser
- The binary uses the system `xdg-open` to open `twitch.tv/activate` in your default browser. If your minimal distro does not include it, install `xdg-utils`.

### 4. Minimum `glibc` requirement
- Binaries built in this environment link against symbols up to `GLIBC_2.34` (compatible with Ubuntu 22.04+, Debian 12+, Fedora 35+, etc.). If you need compatibility with older systems, compile on a machine or container with your target `glibc` version.

---

## License
Licensed under **GNU GPL-3.0-only**. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

</details>
