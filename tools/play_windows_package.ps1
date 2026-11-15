$ErrorActionPreference = 'Stop'
$kit = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'kit-manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$packageRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot $kit.package_directory))
if (-not $packageRoot.StartsWith($PSScriptRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Package is outside acceptance kit' }
$saveDirectory = Join-Path $PSScriptRoot 'play-saves'
$null = New-Item -ItemType Directory -Path $saveDirectory -Force
# This launcher is invoked explicitly by the player for interactive play.
Start-Process -FilePath (Join-Path $packageRoot 'tunshi_game.exe') -ArgumentList @('--save-dir', ('"' + $saveDirectory + '"')) -WorkingDirectory $packageRoot -WindowStyle Normal
