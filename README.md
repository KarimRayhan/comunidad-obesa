# Comunidad Obesa

Launcher y servidor comunitario para Uncharted Multiplayer PC. Este repositorio publica las modificaciones sobre [Uncharted Multiplayer PC v2026.12.04-2](https://github.com/Sasiraj123/Uncharted-Multiplayer-on-PC/releases/tag/v2026.12.04-2) y los archivos firmados del canal de actualización. Conserva las atribuciones y la licencia GPL v2 o posterior del proyecto original. Cada jugador usa su propia instalación compatible y su copia del juego.

## Actualizaciones

El launcher de Comunidad Obesa consulta GitHub Releases al abrir. Verifica la firma RSA del manifiesto con la clave pública instalada y verifica el tamaño y SHA-256 del ZIP antes de reemplazar sus archivos. Si ya estás al día o GitHub no responde, el launcher abre normalmente. Se conservan los datos de cuenta y la configuración del cliente. Si una descarga tarda más que la espera inicial, se puede aplicar la próxima vez que abras el launcher.

La instalación previa al actualizador requiere aplicar una vez el paquete de actualización que proporciona el administrador. El paquete del canal de GitHub contiene el ejecutable y los scripts de Comunidad Obesa.

## Compilación

1. Descargá el archivo de código fuente de la versión enlazada arriba. Copiá encima `gow3_pc/` y los archivos del launcher de `lanceur/` de este repositorio.
2. En MSYS2 CLANG64, seguí `gow3_pc/packaging/windows/README.md` y ejecutá `bash gow3_pc/build.sh`. El runtime de esa compilación se empaqueta como `moteur/gow3_pc/out/community-runtime/Uncharted.exe`.
3. Para el launcher, ejecutá desde la raíz del árbol `clang -O2 -Wall -Wno-misleading-indentation lanceur/u3_lanceur.c -o ComunidadObesa-Red.exe -lSDL3 -l:libz.a -l:libzstd.a -lws2_32 -lole32 -lshell32 -lwinhttp -lbcrypt -ldwmapi -luuid -ladvapi32 -mwindows`.
4. En el directorio de publicación, prepará los dos ejecutables, `community-play.cmd`, `community-start.cmd` y `moteur/tools/probe_uncharted.py`. Ejecutá `python lanceur/Preparar-Release.py N payload assets` con un número de versión superior al de la publicación anterior. Firmá `assets/community-update.json` con `lanceur/Firmar-Actualizacion.ps1` usando la clave de publicación. Subí el manifiesto, su firma y el ZIP con los nombres generados a la nueva Release.

El backend local se ejecuta con `python backend/server.py` y permite configurar cuenta, perfil y juego. Los perfiles y la base SQLite pertenecen a cada instalación del backend.
