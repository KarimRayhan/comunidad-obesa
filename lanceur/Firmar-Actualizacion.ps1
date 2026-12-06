param(
    [Parameter(Mandatory=$true)][string]$Llave,
    [Parameter(Mandatory=$true)][string]$Publica,
    [string]$Manifiesto,
    [string]$Firma
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security
$scope = [System.Security.Cryptography.DataProtectionScope]::CurrentUser
$context = [Text.Encoding]::UTF8.GetBytes('Comunidad Obesa releases v1')
$rsa = New-Object System.Security.Cryptography.RSACryptoServiceProvider 3072
$rsa.PersistKeyInCsp = $false
try {
    if (Test-Path -LiteralPath $Llave) {
        $blob = [System.Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($Llave),$context,$scope)
        try { $rsa.ImportCspBlob($blob) } finally { [Array]::Clear($blob,0,$blob.Length) }
    } else {
        $blob = $rsa.ExportCspBlob($true)
        try {
            $encrypted = [System.Security.Cryptography.ProtectedData]::Protect($blob,$context,$scope)
            $file = [IO.File]::Open($Llave,[IO.FileMode]::CreateNew)
            try { $file.Write($encrypted,0,$encrypted.Length) } finally { $file.Dispose() }
        } finally { [Array]::Clear($blob,0,$blob.Length) }
    }
    $public = $rsa.ExportParameters($false)
    $value = @{
        modulus = [Convert]::ToBase64String($public.Modulus)
        exponent = [Convert]::ToBase64String($public.Exponent)
    } | ConvertTo-Json -Compress
    [IO.File]::WriteAllText($Publica,$value,[Text.Encoding]::ASCII)
    if ($Manifiesto -and $Firma) {
        $sha = [System.Security.Cryptography.CryptoConfig]::MapNameToOID('SHA256')
        $signed = $rsa.SignData([IO.File]::ReadAllBytes($Manifiesto),$sha)
        [IO.File]::WriteAllBytes($Firma,$signed)
    }
} finally { $rsa.Dispose() }
