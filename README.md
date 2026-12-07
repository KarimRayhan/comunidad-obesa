# Comunidad Obesa

Launcher y servidor comunitario para Uncharted Multiplayer PC. Este repositorio publica las modificaciones sobre [Uncharted Multiplayer PC v2026.12.04-2](https://github.com/Sasiraj123/Uncharted-Multiplayer-on-PC/releases/tag/v2026.12.04-2) y los archivos firmados del canal de actualización. Conserva las atribuciones y la licencia GPL v2 o posterior del proyecto original. Cada jugador usa su propia instalación compatible y su copia del juego.

## Actualizaciones

Para usar la entrega en Windows, abrí `../Cliente/ComunidadObesa-Red.exe`. Si ya tenés Comunidad Obesa, elegí esa instalación. Si es tu primera vez, seleccioná tu cliente de Uncharted Multiplayer PC y tu copia del juego CUSA02320. El mismo acceso abre el launcher habitual en los siguientes arranques.

Para una instalación existente basta con reabrir su `ComunidadObesa-Red.exe`. La v5 firmada está publicada en el canal de GitHub. Se comprobó la descarga y aplicación de v4 a v5 en una instalación simulada, junto con la conservación de un perfil de prueba.

Desde v6, el pie de la ventana muestra la versión aplicada. Una instalación nueva importa los datos y dependencias desde una copia local compatible, conserva las fechas de cache y usa el launcher de Comunidad Obesa. El servidor privado todavía no distribuye los paquetes base, Net18, las fichas ni el texto de red con contenido real. GitHub Releases distribuye el launcher y el runtime, y el juego base CUSA02320 1.02 sigue siendo un requisito local.

Arena Survival admite cuatro jugadores por defecto desde v11. En partida se verificaron el inicio con los cuatro cuerpos y el ajuste que evita el cruce de posiciones tras recibir daño o reaparecer.

Desde v12, **Ajustes → Pruebas** abre **Funciones experimentales**. Arena para cinco viene apagada y el ajuste se aplica al volver a abrir el juego.

- **Arena para 5 jugadores** requiere v12 en todos los clientes y `U3LATAM_ARENA5=1` en el backend de pruebas, enlazado a localhost o a la interfaz Hamachi configurada. El anfitrión debe activar la opción antes de crear la sala privada de Arena Survival. El protocolo de salas acepta cinco plazas y rechaza la sexta en pruebas automatizadas. Sigue pendiente una partida real completa de cinco jugadores.
En v13, el aviso inicial de Comunidad Obesa muestra la imagen de bienvenida bajo el mensaje. La imagen se incorpora al runtime durante la compilación y está disponible aunque Discord no responda.

La v14 retira **Límite de enemigos x2**. Una partida de Arena Survival con cuatro jugadores y el ajuste activo se cerró en `NpcManager::Register` al intentar superar la comprobación `m_npcCount < 9`. El motor vuelve a usar su presupuesto original y conserva la protección.

### Prueba de Aventura para cuatro

Desde v15, **Ajustes → Pruebas → Aventura Airport de 4** habilita el modo experimental en **Airport** (`NET_GAME_COOP_AIRPORT`, tipo `0x0b`). Viene apagado. Los cuatro clientes deben activarlo antes de tocar **Jugar** y entrar en la sala antes de iniciar la partida. Para recopilar estados de aparición y fundido, usar `GOW3_U3MP_DIAG=1` y `U3LATAM_ARENA_FADE_DIAG=1`.

El servidor ya admite salas de cuatro. El anfitrión pide esa capacidad solo desde el inicio de una partida privada de Airport con cuatro integrantes. El motor asigna al cuarto tracker el equipo 0 y reutiliza la apariencia de Drake y el primer punto de aparición. Su actor se registra como `NetCharacter-3`. Los límites originales de los NPC siguen activos.

Las comprobaciones automatizadas cubren la selección de Airport, el equipo, la copia de la apariencia y el índice del punto de aparición. La primera prueba en juego debe verificar la cinemática inicial, cuatro cuerpos independientes, daño y reanimación del cuarto jugador, y el paso por un checkpoint. El ingreso tardío y la reconexión quedan para pruebas posteriores.

El launcher de Comunidad Obesa consulta GitHub Releases al abrir. Verifica la firma RSA del manifiesto con la clave pública instalada y verifica el tamaño y SHA-256 del ZIP antes de reemplazar sus archivos. Si ya estás al día o GitHub no responde, el launcher abre normalmente. Se conservan los datos de cuenta y la configuración del cliente. Si una descarga tarda más que la espera inicial, se puede aplicar la próxima vez que abras el launcher.

Descargá [ComunidadObesa-Red.exe](https://github.com/KarimRayhan/comunidad-obesa/releases/download/v1-instalador/ComunidadObesa-Red.exe). Si detecta `Cliente-Comunidad`, abre el launcher y consulta las actualizaciones. Si todavía faltan carpetas, muestra una ventana para elegir el cliente, el juego de PS4 y dónde instalar. Después abre el launcher automáticamente. La instalación conserva la ubicación elegida y deja configurado el servidor de Hamachi de Comunidad Obesa.

## Compilación

Cuando esté disponible un certificado Authenticode de confianza, usá `lanceur/Firmar-Ejecutables.ps1` para firmar el launcher instalado y el runtime antes de generar `community-update.zip`. Luego generá y firmá el manifiesto del autoactualizador con el procedimiento habitual. Firmá el ejecutable del instalador después de compilarlo y antes de publicarlo. Así queda incluida en el manifiesto la huella de los binarios firmados.

Para jugar con cuatro, creá una sala de Co-op Arena Survival y usá la misma versión de Comunidad Obesa en todos los clientes. El límite de Co-op Adventure se conserva. En el laboratorio, `U3LATAM_ARENA4=0` permite hacer pruebas con el límite de tres.

1. Descargá el archivo de código fuente de la versión enlazada arriba. Copiá encima `gow3_pc/` y los archivos del launcher de `lanceur/` de este repositorio.
2. En MSYS2 CLANG64, seguí `gow3_pc/packaging/windows/README.md` y ejecutá `bash gow3_pc/build.sh`. El runtime de esa compilación se empaqueta como `moteur/gow3_pc/out/community-runtime/Uncharted.exe`.
3. Para el launcher, ejecutá desde la raíz del árbol `clang -O2 -Wall -Wno-misleading-indentation lanceur/u3_lanceur.c -o ComunidadObesa-Red.exe -lSDL3 -l:libz.a -l:libzstd.a -lws2_32 -lole32 -lshell32 -lwinhttp -lbcrypt -ldwmapi -luuid -ladvapi32 -mwindows`.
4. En el directorio de publicación, prepará los dos ejecutables, `community-play.cmd`, `community-start.cmd` y `moteur/tools/probe_uncharted.py`. Ejecutá `python lanceur/Preparar-Release.py N payload assets` con un número de versión superior al de la publicación anterior. Firmá `assets/community-update.json` con `lanceur/Firmar-Actualizacion.ps1` usando la clave de publicación. Subí el manifiesto, su firma y el ZIP con los nombres generados a la nueva Release.
5. Para compilar el instalador, prepará un ZIP con `Instalar-Amigos.ps1`, los archivos de instalación en `payload/` (incluida la clave pública), `LICENSE`, `SOURCES.txt` y `licenses-msys2/` para las dependencias redistribuidas. `community-host.txt` es opcional y admite una IPv4 de Hamachi. Ejecutá `powershell -File lanceur/Compilar-Instalador.ps1 -Paquete comunidad.zip -Salida ComunidadObesa-Instalar.exe`. Publicá el instalador en una Release con `--latest=false` para mantener el canal automático en la última versión firmada.

El backend local se ejecuta con `python backend/server.py` y permite configurar cuenta, perfil y juego. Los perfiles y la base SQLite pertenecen a cada instalación del backend.
