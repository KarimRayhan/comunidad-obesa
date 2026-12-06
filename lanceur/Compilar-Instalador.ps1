param(
    [Parameter(Mandatory=$true)][string]$Paquete,
    [Parameter(Mandatory=$true)][string]$Salida
)
$ErrorActionPreference = 'Stop'
$packagePath = (Resolve-Path -LiteralPath $Paquete).Path
$outputPath = [IO.Path]::GetFullPath($Salida)
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$compilerArgs = @(
    '/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/codepage:65001',
    '/reference:System.Windows.Forms.dll', '/reference:System.IO.Compression.dll',
    '/reference:System.IO.Compression.FileSystem.dll', "/resource:$packagePath,comunidad.zip",
    "/out:$outputPath", "$PSScriptRoot\Instalador-Comunidad.cs"
)
& $csc @compilerArgs
if ($LASTEXITCODE -ne 0) { throw 'La compilación del instalador falló.' }
