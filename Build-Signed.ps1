# Run in Windows PowerShell with a public Code Signing certificate in CurrentUser\My.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Thumbprint)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.Thumbprint -eq $Thumbprint -and $_.HasPrivateKey }
    if (!$cert -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date)) {
        throw 'No valid Code Signing certificate with an available private key in CurrentUser\My.'
    }
    $pf = [Environment]::GetFolderPath('ProgramFilesX86')
    $iscc = @("$pf\Inno Setup 6\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (!$iscc) { $iscc = (Get-Command ISCC.exe).Source }
    $tool = Get-ChildItem "$pf\Windows Kits\10\bin\10.*\x64\signtool.exe" -File |
        Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1 -ExpandProperty FullName
    if (!$tool) { $tool = (Get-Command signtool.exe).Source }

    function Check-Signature([string]$Path) {
        & $tool verify /pa /all /tw $Path
        if ($LASTEXITCODE -ne 0) { throw "Signature verification failed for $Path" }
        $sig = Get-AuthenticodeSignature -LiteralPath $Path
        if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Thumbprint -ne $Thumbprint -or !$sig.TimeStamperCertificate) {
            throw "Unexpected publisher or missing timestamp for $Path"
        }
    }

    & .\Build.cmd --batch
    if ($LASTEXITCODE -ne 0) { throw 'MSBuild failed.' }
    $stage = 'obj\sign-' + [guid]::NewGuid().ToString('N')
    New-Item -ItemType Directory -Path $stage -Force | Out-Null
    $app = "$stage\RPDF.exe"
    Copy-Item -LiteralPath 'bin\Release\RPDF.exe' -Destination $app
    $parameters = @('/sha1',$Thumbprint,'/fd','SHA256','/tr','http://timestamp.digicert.com','/td','SHA256')
    & $tool sign @parameters $app
    if ($LASTEXITCODE -ne 0) { throw 'Viewer signing failed.' }
    Check-Signature $app

    # Inno expands $q to a quote and $f to the quoted path being signed.
    $signCommand = '/Srpdf=$q' + $tool + '$q sign ' + ($parameters -join ' ') + ' $f'
    & $iscc "/DSignedStage=$stage" $signCommand 'Setup.iss'
    if ($LASTEXITCODE -ne 0) { throw 'Signed installer build failed.' }
    $installer = "$stage\RPDF-Setup-x64.exe"
    Check-Signature $installer
    $uninstallers = @(Get-ChildItem -LiteralPath $stage -Filter 'unins*.e*' -File)
    foreach ($u in $uninstallers) { Check-Signature $u.FullName }
    New-Item -ItemType Directory -Path 'dist\signed' -Force | Out-Null
    Copy-Item -LiteralPath $app,$installer -Destination 'dist\signed' -Force
    Write-Host "Signed files: dist\signed. Publisher: $($cert.Subject)"
} finally {
    Pop-Location
}
