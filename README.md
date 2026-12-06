# Comunidad Obesa

Launcher y servidor comunitario para Uncharted Multiplayer PC. Este repositorio publica las modificaciones sobre [Uncharted Multiplayer PC v2026.12.04-2](https://github.com/Sasiraj123/Uncharted-Multiplayer-on-PC/releases/tag/v2026.12.04-2) y los archivos firmados del canal de actualización. Conserva las atribuciones y la licencia GPL v2 o posterior del proyecto original. Cada jugador usa su propia instalación compatible y su copia del juego.

## Actualizaciones

El launcher de Comunidad Obesa consulta GitHub Releases al abrir. Verifica la firma RSA del manifiesto con la clave pública instalada y verifica el tamaño y SHA-256 del ZIP antes de reemplazar sus archivos. Si ya estás al día o GitHub no responde, el launcher abre normalmente. Se conservan los datos de cuenta y la configuración del cliente. Si una descarga tarda más que la espera inicial, se puede aplicar la próxima vez que abras el launcher.

Descargá [ComunidadObesa-Red.exe](https://github.com/KarimRayhan/comunidad-obesa/releases/download/v1-instalador/ComunidadObesa-Red.exe). Si detecta `Cliente-Comunidad`, abre el launcher y consulta las actualizaciones. Si todavía faltan carpetas, muestra una ventana para elegir el cliente, el juego de PS4 y dónde instalar. Después abre el launcher automáticamente. La instalación conserva la ubicación elegida y deja configurado el servidor de Hamachi de Comunidad Obesa.

## Compilación

En Comunidad Obesa, la opción Arena 4 queda activada por defecto desde v2 y conserva la elección del jugador. La v3 permite que `AssignTeams` incluya a los cuatro participantes. La v4 permite que el cuarto comparta un punto de aparición válido y que conserve el equipo cooperativo al entrar tarde. Para probarlo, creá una sala nueva de Co-op Arena Survival con cuatro clientes actualizados. El parche de cuatro plazas es experimental.

1. Descargá el archivo de código fuente de la versión enlazada arriba. Copiá encima `gow3_pc/` y los archivos del launcher de `lanceur/` de este repositorio.
2. En MSYS2 CLANG64, seguí `gow3_pc/packaging/windows/README.md` y ejecutá `bash gow3_pc/build.sh`. El runtime de esa compilación se empaqueta como `moteur/gow3_pc/out/community-runtime/Uncharted.exe`.
3. Para el launcher, ejecutá desde la raíz del árbol `clang -O2 -Wall -Wno-misleading-indentation lanceur/u3_lanceur.c -o ComunidadObesa-Red.exe -lSDL3 -l:libz.a -l:libzstd.a -lws2_32 -lole32 -lshell32 -lwinhttp -lbcrypt -ldwmapi -luuid -ladvapi32 -mwindows`.
4. En el directorio de publicación, prepará los dos ejecutables, `community-play.cmd`, `community-start.cmd` y `moteur/tools/probe_uncharted.py`. Ejecutá `python lanceur/Preparar-Release.py N payload assets` con un número de versión superior al de la publicación anterior. Firmá `assets/community-update.json` con `lanceur/Firmar-Actualizacion.ps1` usando la clave de publicación. Subí el manifiesto, su firma y el ZIP con los nombres generados a la nueva Release.
5. Para compilar el instalador, prepará un ZIP con `Instalar-Amigos.ps1`, los archivos de instalación en `payload/` (incluida la clave pública), `LICENSE`, `SOURCES.txt` y `licenses-msys2/` para las dependencias redistribuidas. `community-host.txt` es opcional y admite una IPv4 de Hamachi. Ejecutá `powershell -File lanceur/Compilar-Instalador.ps1 -Paquete comunidad.zip -Salida ComunidadObesa-Instalar.exe`. Publicá el instalador en una Release con `--latest=false` para mantener el canal automático en la última versión firmada.

El backend local se ejecuta con `python backend/server.py` y permite configurar cuenta, perfil y juego. Los perfiles y la base SQLite pertenecen a cada instalación del backend.
