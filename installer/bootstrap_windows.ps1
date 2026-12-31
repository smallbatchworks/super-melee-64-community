[CmdletBinding()]
param(
    [string]$Rom,
    [string]$Melee,
    [string]$InstallFolder = (Join-Path $env:LOCALAPPDATA 'SuperMelee64Community'),
    [switch]$Check,
    [switch]$SkipShortcut
)

$ErrorActionPreference = 'Stop'
$official = 'https://github.com/memelees/super-melee-64/releases/download/v0.6.0-beta.9'
$unpackerUrl = 'https://github.com/jrathlev/InnoUnpacker-Windows-GUI/releases/download/ui_2_2_14/innounp-2.zip'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch = Join-Path $tempRoot ('SuperMelee64-Setup-' + [Guid]::NewGuid().ToString('N'))

function Select-GameFile([string]$Title, [string]$Filter) {
    Add-Type -AssemblyName System.Windows.Forms
    $picker = New-Object System.Windows.Forms.OpenFileDialog
    try {
        $picker.Title = $Title
        $picker.Filter = $Filter
        $picker.CheckFileExists = $true
        if ($picker.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
            return $picker.FileName
        }
    } finally {
        $picker.Dispose()
    }
}

function Get-Sha256([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '')
    } finally {
        $sha.Dispose()
        $stream.Dispose()
    }
}

function Get-VerifiedDownload([string]$Url, [string]$Name, [string]$Digest) {
    $cache = Join-Path $InstallFolder 'Downloads'
    [void][IO.Directory]::CreateDirectory($cache)
    $saved = Join-Path $cache $Name
    if ((Test-Path -LiteralPath $saved -PathType Leaf) -and (Get-Sha256 $saved) -ieq $Digest) { return $saved }
    $destination = Join-Path $scratch $Name
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $destination -TimeoutSec 180
    if ((Get-Sha256 $destination) -ine $Digest) {
        throw "Checksum mismatch for $Name. Download a fresh copy and try again."
    }
    Copy-Item -LiteralPath $destination -Destination $saved -Force
    return $destination
}

try {
    foreach ($root in @("$InstallFolder\Workspace","$env:LOCALAPPDATA\Memelees\SuperMelee64\Workspace","$HOME\.super-melee64","$HOME\.super-melee64-community")) {
        foreach ($dir in 'sm64ex-source','sm64coopdx-melee') {
            $candidate = "$root\work\$dir\baserom.us.z64"
            if (!$Rom -and (Test-Path -LiteralPath $candidate -PathType Leaf) -and (Get-FileHash -LiteralPath $candidate -Algorithm SHA1).Hash -eq '9bef1128717f958171a4afac3ed78ee2bb4e86ce') { $Rom = $candidate }
        }
        $candidate = "$root\work\game-inputs\Melee.iso"
        if (!$Melee -and (Test-Path -LiteralPath $candidate -PathType Leaf) -and (Get-FileHash -LiteralPath $candidate -Algorithm MD5).Hash -eq '0e63d4223b01d9aba596259dc155a174') { $Melee = $candidate }
    }
    if (!$Rom) {
        Write-Host 'Choose your original US Super Mario 64 ROM.'
        $Rom = Select-GameFile 'Choose the original US Super Mario 64 ROM' 'Super Mario 64 ROM (*.z64)|*.z64'
    }
    if (!$Rom) { Write-Host 'Setup cancelled.'; exit 0 }
    if (!$Melee) {
        Write-Host 'Choose your original USA Rev 2 Melee disc image.'
        $Melee = Select-GameFile 'Choose the original USA Rev 2 Melee disc image' 'Melee disc image (*.iso;*.gcm)|*.iso;*.gcm'
    }
    if (!$Melee) { Write-Host 'Setup cancelled.'; exit 0 }
    $Rom = (Resolve-Path -LiteralPath $Rom).ProviderPath
    $Melee = (Resolve-Path -LiteralPath $Melee).ProviderPath
    $InstallFolder = [IO.Path]::GetFullPath($InstallFolder)

    Write-Host 'Downloading and verifying Windows setup tools...'
    [void](New-Item -Path $scratch -ItemType Directory)
    $ProgressPreference = 'SilentlyContinue'
    $unpackerZip = Get-VerifiedDownload $unpackerUrl 'innounp-2.zip' '078ddb005aa17e669f0b5545980bff92200f7401418174172dca0d75f9e5d8f0'
    $bundle = Get-VerifiedDownload "$official/SuperMelee64-0.6.0-beta.9-Windows-x64-Setup.exe" 'beta9-source-tools.exe' '0e5eb19290546421ab92261190cfdf7f7817394b24fdff3211af7602415b8e48'
    $manifestPath = Get-VerifiedDownload "$official/native-installer-manifest.json" 'native-installer-manifest.json' '0d5cb8622306756944a27ef42bb7ca0acd799ac8c1ebddd6568937caecf97c62'
    $utilityPath = Join-Path $scratch 'unpacker'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($unpackerZip, $utilityPath)
    $unpacker = @(Get-ChildItem -LiteralPath $utilityPath -Recurse -File -Filter 'innounp.exe')
    if ($unpacker.Count -ne 1) { throw 'The unpacker download is incomplete.' }
    $extractTo = Join-Path $scratch 'extracted'
    [void](New-Item $extractTo -ItemType Directory)

    # The pinned upstream installer is read as an archive. Its executable
    # entry point, game setup, registry registration and shortcuts are unused.
    & $unpacker[0].FullName -x -b -q -n "-d$extractTo" $bundle '{app}\Python\*' '{app}\Tools\*' | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Could not unpack the verified Windows setup tools.' }
    $package = Join-Path $extractTo '{app}'
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    $expected = @($manifest.files.PSObject.Properties | Where-Object { $_.Name -match '^(Python|Tools)/' })
    $actual = @(Get-ChildItem -LiteralPath (Join-Path $package 'Python'),(Join-Path $package 'Tools') -Recurse -File -Force)
    if (!$expected.Count -or $actual.Count -ne $expected.Count) { throw 'The setup tool files differ from the published manifest.' }
    foreach ($entry in $expected) {
        $file = Join-Path $package $entry.Name
        if ((Get-Sha256 $file) -ine $entry.Value) {
            throw ('The setup tool failed verification: ' + $entry.Name)
        }
    }

    $env:PYTHONHOME = Join-Path $package 'Python'
    $env:PYTHONNOUSERSITE = '1'
    $python = Join-Path $env:PYTHONHOME 'python.exe'
    $arguments = @('-B', '-X', 'utf8', (Join-Path $PSScriptRoot 'install_windows.py'),
                   '--package', $package, '--rom', $Rom, '--melee', $Melee, '--data', $InstallFolder)
    if ($Check) { $arguments += '--check' }
    if ($SkipShortcut) { $arguments += '--skip-shortcut' }
    & $python @arguments
    exit $LASTEXITCODE
} catch {
    Write-Host "Community setup stopped. $($_.Exception.Message)" -ForegroundColor Red
    exit 1
} finally {
    if (Test-Path -LiteralPath $scratch) {
        $resolved = (Resolve-Path -LiteralPath $scratch).ProviderPath
        if ($resolved -eq $scratch -and (Split-Path -Parent $resolved) -eq $tempRoot.TrimEnd('\')) {
            Remove-Item -LiteralPath $resolved -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
