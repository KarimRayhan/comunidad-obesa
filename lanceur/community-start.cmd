@echo off
setlocal
if "%~3"=="" (
  echo Usage: start_lab.cmd "installed client folder" "game folder" nickname [server IPv4] [party room hex]
  exit /b 2
)
set "LAB=%~4"
if not defined LAB set "LAB=127.0.0.1"
if not exist "%~1\jouer.cmd" (echo Missing jouer.cmd & exit /b 2)
if not exist "%~1\donnees\u3online" (echo Missing installed multiplayer resources & exit /b 2)
if not exist "%~2\big3-ps4_Shipping.elf" (echo Check game folder & exit /b 2)
rem probe_uncharted.py applies test-env.txt after the lab endpoint settings.
if exist "%~1\moteur\analysis\uncharted-user\test-env.txt" (
  echo Remove test-env.txt from the laboratory copy before launching.
  exit /b 2
)
set "UNCHARTED_INSTANCE=1"
set "UNCHARTED_PROBE_EXE="
if defined U3_COMMUNITY_SESSION if "%LAB%"=="%U3_COMMUNITY_HOST%" set "UNCHARTED_PROBE_EXE=%~1\moteur\gow3_pc\out\community-runtime\Uncharted.exe"
set "UNCHARTED_TEST_PROBE_EXE="
set "U3M_JEU=%~2"
set "U3M_MOTEUR=%~1\moteur"
if not defined U3_COMMUNITY_SESSION set "UNCHARTED_UPDATE="
set "GOW3_U3MP_NAME=%~3"
set "GOW3_U3MP_JOIN_ROOM=%~5"
set "GOW3_U3MP_NET=1"
set "GOW3_U3MP_NET18=1"
set "GOW3_U3MP_TRACE=1"
set "GOW3_U3MP_DIAG=1"
set "GOW3_U3MP_COOP_SEUL=1"
if not defined GOW3_U3MP_TEST_CHARACTER set "GOW3_U3MP_TEST_CHARACTER=0"
if defined U3_COMMUNITY_SESSION set "GOW3_U3MP_TEST_CHARACTER=0"
set "GOW3_U3MP_SERVER=%LAB%:7303"
set "GOW3_U3MP_RELAY=%LAB%:7305"
if not defined U3LATAM_HTTP_PORT set "U3LATAM_HTTP_PORT=8080"
set "GOW3_U3MP_CDN=%LAB%:%U3LATAM_HTTP_PORT%"
set "GOW3_U3MP_CDN2=%LAB%:%U3LATAM_HTTP_PORT%"
set "GOW3_U3MP_TV=http://%LAB%:%U3LATAM_HTTP_PORT%/u3tv/liste.txt"
set "GOW3_U3MP_ANNUAIRE="
set "GOW3_U3MP_CLE="
set "GOW3_U3MP_FRIENDS="
set "GOW3_U3MP_PROFILE=0"
set "GOW3_U3MP_PUBLISH=0"
if "%LAB%"=="127.0.0.1" (
  set "GOW3_U3MP_PROFILE=1"
  set "GOW3_U3MP_PUBLISH=1"
)
if defined U3_COMMUNITY_SESSION if "%LAB%"=="%U3_COMMUNITY_HOST%" (
  set "GOW3_U3MP_PROFILE=1"
  set "GOW3_U3MP_PUBLISH=1"
  set "GOW3_U3MP_ANNUAIRE=%LAB%:7302"
  set "GOW3_U3MP_CLE=%U3_COMMUNITY_SESSION%"
)
set "GOW3_U3MP_LOCAL_PROFILE=0"
if not defined U3LATAM_ARENA4 set "U3LATAM_ARENA4=0"
call "%~1\jouer.cmd"
