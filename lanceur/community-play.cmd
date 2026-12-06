@echo off
setlocal
if not defined U3_COMMUNITY_SESSION exit /b 2
if not exist "%~dp0moteur\gow3_pc\out\community-runtime\Uncharted.exe" exit /b 3
if not defined U3_COMMUNITY_HOST set "U3_COMMUNITY_HOST=127.0.0.1"
if not defined U3M_JEU exit /b 2
set "U3LATAM_HTTP_PORT=8080"
call "%~dp0community-start.cmd" "%~dp0." "%U3M_JEU%" "%GOW3_U3MP_NAME%" "%U3_COMMUNITY_HOST%"
exit /b %errorlevel%
