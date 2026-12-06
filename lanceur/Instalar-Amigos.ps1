param(
    [string]$Cliente,
    [string]$Juego,
    [string]$Actualizacion,
    [string]$Destino = (Join-Path $PSScriptRoot 'Cliente-Comunidad'),
    [string]$RutaResultado,
    [switch]$Interactivo,
    [switch]$SoloActualizar
)
$ErrorActionPreference = 'Stop'
if ($Interactivo) {
    Add-Type -AssemblyName System.Windows.Forms
    function Elegir-Carpeta([string]$Mensaje, [bool]$Nueva = $false) {
        $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
        try {
            $dialog.Description = $Mensaje
            $dialog.ShowNewFolderButton = $Nueva
            if ($dialog.ShowDialog() -eq 'OK') { return $dialog.SelectedPath }
        } finally { $dialog.Dispose() }
    }
    if ($SoloActualizar) {
        $Destino = Elegir-Carpeta 'Elegí la carpeta Cliente-Comunidad que ya usás.'
        if (-not $Destino) { return }
    } else {
        $form = New-Object Windows.Forms.Form
        $form.Text = 'Comunidad Obesa'
        $form.ClientSize = [Drawing.Size]::new(580, 280)
        $form.StartPosition = 'CenterScreen'
        $form.FormBorderStyle = 'FixedDialog'
        $form.MaximizeBox = $false
        $fields = @{}
        function Add-FolderRow([string]$key, [string]$label, [int]$y, [bool]$newFolder = $false) {
            $caption = New-Object Windows.Forms.Label
            $caption.Text = $label
            $caption.SetBounds(16, $y, 548, 18)
            $field = New-Object Windows.Forms.TextBox
            $field.SetBounds(16, ($y + 20), 440, 24)
            $browse = New-Object Windows.Forms.Button
            $browse.Text = 'Elegir…'
            $browse.SetBounds(464, ($y + 18), 100, 26)
            $browse.Tag = @($field, $label, $newFolder)
            $browse.Add_Click({
                param($sender, $eventArgs)
                $folder = Elegir-Carpeta $sender.Tag[1] $sender.Tag[2]
                if ($folder) { $sender.Tag[0].Text = $folder }
            })
            $form.Controls.AddRange(@($caption, $field, $browse))
            $fields[$key] = $field
        }
        Add-FolderRow 'client' 'Instalación local con los datos de Uncharted Multiplayer PC' 12
        Add-FolderRow 'game' 'Juego de PS4 (carpeta CUSA02320)' 64
        Add-FolderRow 'target' 'Dónde instalar Comunidad Obesa' 116 $true
        Add-FolderRow 'patch' 'Parche 1.02 (opcional si está en otra carpeta)' 168
        $fields['target'].Text = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'ComunidadObesa'
        $start = New-Object Windows.Forms.Button
        $start.Text = 'Instalar y abrir'
        $start.DialogResult = 'OK'
        $start.SetBounds(424, 232, 140, 30)
        $existing = New-Object Windows.Forms.Button
        $existing.Text = 'Ya tengo Comunidad Obesa'
        $existing.DialogResult = 'Retry'
        $existing.SetBounds(16, 232, 192, 30)
        $form.AcceptButton = $start
        $form.Controls.AddRange(@($start, $existing))
        try { $choice = $form.ShowDialog() } finally {
            $Cliente = $fields['client'].Text.Trim()
            $Juego = $fields['game'].Text.Trim()
            $parent = $fields['target'].Text.Trim()
            $Actualizacion = $fields['patch'].Text.Trim()
            $form.Dispose()
        }
        if ($choice -eq 'Retry') {
            $Destino = Elegir-Carpeta 'Elegí la carpeta Cliente-Comunidad que ya usás.'
            if (-not $Destino) { return }
            $SoloActualizar = $true
        } elseif ($choice -eq 'OK') {
            if (-not $Cliente -or -not $Juego -or -not $parent) { throw 'Elegí las tres carpetas requeridas.' }
            $Destino = Join-Path $parent 'Cliente-Comunidad'
            if (Test-Path -LiteralPath $Destino) { throw 'Esa carpeta ya existe. Elegí Ya tengo Comunidad Obesa o instalá en otra ubicación.' }
        } else { return }
    }
}
$Destino = [IO.Path]::GetFullPath($Destino)
function Finalizar-Instalacion([string]$Mensaje) {
    if ($RutaResultado) { [IO.File]::WriteAllText($RutaResultado, $Destino, [Text.UTF8Encoding]::new($false)) }
    elseif ($Interactivo) { [Windows.Forms.MessageBox]::Show($Mensaje, 'Comunidad Obesa') | Out-Null }
}
$communityAddress = '127.0.0.1'
$addressFile = Join-Path $PSScriptRoot 'community-host.txt'
if (Test-Path -LiteralPath $addressFile -PathType Leaf) {
    $communityAddress = [IO.File]::ReadAllText($addressFile).Trim()
    $address = $null
    if (-not [Net.IPAddress]::TryParse($communityAddress, [ref]$address) -or
        $address.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork -or
        $address.ToString() -cne $communityAddress -or
        ($communityAddress -ne '127.0.0.1' -and -not $communityAddress.StartsWith('25.'))) {
        throw 'community-host.txt debe contener 127.0.0.1 o una direccion IPv4 de Hamachi.'
    }
}

function Install-Dlaa([string]$Folder) {
    $out = Join-Path $Folder 'moteur\gow3_pc\out'
    $runtime = Join-Path $out 'community-runtime'
    $files = @('gow3_dlss.dll', 'nvngx_dlss.dll')
    foreach ($name in $files) {
        if (-not (Test-Path -LiteralPath (Join-Path $out $name) -PathType Leaf)) {
            Write-Output 'DLAA quedará disponible cuando estén las dos DLL de DLSS en la instalación del cliente.'
            return
        }
    }
    foreach ($name in $files) {
        $source = Get-Item -LiteralPath (Join-Path $out $name)
        $targetPath = Join-Path $runtime $name
        $target = Get-Item -LiteralPath $targetPath -ErrorAction SilentlyContinue
        if ($target -and $target.Length -eq $source.Length -and $target.LastWriteTimeUtc -eq $source.LastWriteTimeUtc) { continue }
        [IO.File]::Copy($source.FullName, $targetPath, $true)
        [IO.File]::SetLastWriteTimeUtc($targetPath, $source.LastWriteTimeUtc)
    }
    Write-Output 'DLL de DLAA preparadas en el runtime de Comunidad Obesa.'
}

if (Test-Path -LiteralPath $Destino) {
    if (-not (Test-Path -LiteralPath "$Destino\ComunidadObesa-Red.exe") -or
        -not (Test-Path -LiteralPath "$Destino\community-play.cmd") -or
        -not (Test-Path -LiteralPath "$Destino\moteur\gow3_pc\out\community-runtime\Uncharted.exe")) {
        throw 'El destino existente no es una instalación de Comunidad Obesa.'
    }
    $versionPath = Join-Path $Destino 'community-version.txt'
    $packageVersionPath = Join-Path $PSScriptRoot 'payload\community-version.txt'
    if ((Test-Path -LiteralPath $versionPath -PathType Leaf) -and
        (Test-Path -LiteralPath $packageVersionPath -PathType Leaf) -and
        [long]([IO.File]::ReadAllText($versionPath).Trim()) -gt [long]([IO.File]::ReadAllText($packageVersionPath).Trim())) {
        $notice = 'Tu instalación ya tiene una versión más nueva. Abrí ComunidadObesa-Red.exe normalmente.'
        Finalizar-Instalacion $notice
        Write-Output $notice
        return
    }
    $launcherFile = Join-Path $Destino 'ComunidadObesa-Red.exe'
    try {
        $launcherHandle = [IO.File]::Open($launcherFile, 'Open', 'ReadWrite', 'None')
        $launcherHandle.Dispose()
    } catch [IO.IOException] {
        throw 'Cerrá ComunidadObesa-Red.exe antes de actualizar.'
    }
    $runtime = 'moteur\gow3_pc\out\community-runtime\Uncharted.exe'
    Copy-Item -LiteralPath "$PSScriptRoot\payload\$runtime" -Destination (
        Join-Path (Split-Path "$Destino\$runtime") 'Uncharted.pending.exe')
    foreach ($script in @('ComunidadObesa-Red.exe', 'community-play.cmd',
                           'community-start.cmd', 'moteur\tools\probe_uncharted.py')) {
        Copy-Item -LiteralPath "$PSScriptRoot\payload\$script" -Destination "$Destino\$script"
    }
    foreach ($script in @('community_update.py', 'community-update-public.json', 'community-version.txt')) {
        $optional = "$PSScriptRoot\payload\$script"
        if (Test-Path -LiteralPath $optional -PathType Leaf) {
            Copy-Item -LiteralPath $optional -Destination "$Destino\$script"
        }
    }
    $configPath = Join-Path $Destino 'u3_lanceur.ini'
    if ($communityAddress -ne '127.0.0.1' -and (Test-Path -LiteralPath $configPath -PathType Leaf) -and
        -not (Select-String -LiteralPath $configPath -Pattern '^serveur=.+$' -Quiet)) {
        [IO.File]::AppendAllText($configPath, "`r`nserveur=$communityAddress`r`n", [Text.UTF8Encoding]::new($false))
    }
    Install-Dlaa $Destino
    Write-Output 'Runtime preparado. Cerrá el juego y volvé a abrirlo desde tu launcher de Comunidad Obesa.'
    Finalizar-Instalacion "Actualización lista.`n`n$Destino\ComunidadObesa-Red.exe"
    return
}
if ($SoloActualizar) { throw 'Elegí la carpeta Cliente-Comunidad ya instalada.' }
if (-not $Cliente -or -not $Juego) { throw 'Para una instalación nueva, indicá -Cliente y -Juego.' }
$Cliente = (Resolve-Path -LiteralPath $Cliente).Path
$Juego = (Resolve-Path -LiteralPath $Juego).Path
if (-not $Actualizacion -and (Test-Path -LiteralPath "$Juego-patch")) {
    $Actualizacion = "$Juego-patch"
}
if ($Actualizacion) { $Actualizacion = (Resolve-Path -LiteralPath $Actualizacion).Path }
if (-not (Test-Path -LiteralPath "$Cliente\donnees\u3online\VERSION" -PathType Leaf) -or
    -not (Test-Path -LiteralPath "$Cliente\moteur\python\python.exe" -PathType Leaf) -or
    -not (Test-Path -LiteralPath "$Cliente\moteur\gow3_pc\scripts\prepare.py" -PathType Leaf) -or
    -not (Test-Path -LiteralPath "$Cliente\jouer.cmd" -PathType Leaf) -or
    -not (Test-Path -LiteralPath "$Cliente\SDL3.dll" -PathType Leaf) -or
    -not (Test-Path -LiteralPath "$Juego\big3-ps4_Shipping.elf")) { throw 'Revisá las rutas del cliente y del juego.' }
if ($Destino.StartsWith($Cliente + '\', [StringComparison]::OrdinalIgnoreCase) -or
    $Destino.StartsWith($Juego + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Usá una carpeta separada.' }
if ($Cliente -eq $Juego) { throw 'El juego base y el cliente deben tener rutas distintas.' }

function Copy-Tree($From, $To, $Options) {
    & robocopy.exe $From $To @Options /COPY:DAT /DCOPY:DAT /XJ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP
    if ($LASTEXITCODE -ge 8) { throw "No se pudo copiar desde $From" }
}
New-Item -ItemType Directory -Path $Destino | Out-Null
$null = New-Item -ItemType Directory -Path "$Destino\moteur\analysis" -Force
# Keep the original game data and support files without copying another launcher or its settings.
foreach ($relativePath in @('donnees\u3online','donnees\fait','licenses','moteur\launcher\assets',
        'moteur\python','moteur\tools\defaults','moteur\gow3_pc\scripts','moteur\gow3_pc\fsr4_shaders')) {
    $sourcePath = Join-Path $Cliente $relativePath
    if (Test-Path -LiteralPath $sourcePath -PathType Container) {
        Copy-Tree $sourcePath (Join-Path $Destino $relativePath) @('/E','/XD','__pycache__')
    }
}
foreach ($relativePath in @('jouer.cmd','donnees.txt','LICENSE.txt','SDL3.dll','libiconv-2.dll',
        'moteur\VERSION','moteur\tools\hang_report.py','moteur\tools\net_overlay.py',
        'moteur\gow3_pc\out\gow3_dlss.dll','moteur\gow3_pc\out\nvngx_dlss.dll')) {
    $sourcePath = Join-Path $Cliente $relativePath
    if (Test-Path -LiteralPath $sourcePath -PathType Leaf) {
        $targetPath = Join-Path $Destino $relativePath
        $null = New-Item -ItemType Directory -Path (Split-Path -Parent $targetPath) -Force
        [IO.File]::Copy($sourcePath, $targetPath)
        [IO.File]::SetLastWriteTimeUtc($targetPath, [IO.File]::GetLastWriteTimeUtc($sourcePath))
    }
}
$relative = 'moteur\analysis\uncharted-user\download0\CUSA02320'
if (Test-Path -LiteralPath "$Cliente\$relative\net18.bin") {
    Copy-Tree "$Cliente\$relative" "$Destino\$relative" @('net18.bin','net18.ps4.bin','net18.ps4.bin.src')
    if (Test-Path -LiteralPath "$Cliente\$relative\u3port") {
        Copy-Tree "$Cliente\$relative\u3port" "$Destino\$relative\u3port" @('/S','fiches.psarc.crypt','*.pak','*.bnk')
    }
    if (Test-Path -LiteralPath "$Cliente\$relative\build\main\text1") {
        Copy-Tree "$Cliente\$relative\build\main\text1" "$Destino\$relative\build\main\text1" @('*.networking')
    }
} else {
    Write-Warning 'La copia original todavía no tiene Net18 en caché. Hace falta una caché compatible o los recursos CDN autorizados para entrar.'
}
Copy-Tree "$PSScriptRoot\payload" $Destino @('/E')
if (Test-Path -LiteralPath "$PSScriptRoot\licenses-msys2" -PathType Container) {
    Copy-Tree "$PSScriptRoot\licenses-msys2" "$Destino\licenses\comunidad-msys2" @('/E')
}
foreach ($notice in @('LICENSE', 'SOURCES.txt')) {
    $noticePath = Join-Path $PSScriptRoot $notice
    if (Test-Path -LiteralPath $noticePath -PathType Leaf) {
        Copy-Item -LiteralPath $noticePath -Destination (Join-Path $Destino "Comunidad-$notice")
    }
}
Install-Dlaa $Destino
$config = @("jeu=$Juego", "maj=$Actualizacion", "serveur=$communityAddress", 'maj_url=0', 'journaux=0', 'langue=1', 'voix=en')
[IO.File]::WriteAllLines("$Destino\u3_lanceur.ini", $config, [Text.UTF8Encoding]::new($false))
Write-Output "Launcher: $Destino\ComunidadObesa-Red.exe"
Finalizar-Instalacion "Instalación lista.`n`n$Destino\ComunidadObesa-Red.exe"
