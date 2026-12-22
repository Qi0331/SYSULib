param([switch]$SeedDemo)
$ErrorActionPreference = 'Stop'
$server = Get-ChildItem -LiteralPath $PSScriptRoot -Directory | ForEach-Object {
    if (Test-Path -LiteralPath (Join-Path $_.FullName 'Qt6Core.dll')) {
        Get-Item -LiteralPath (Join-Path $_.FullName 'LibraryServer.exe') -ErrorAction SilentlyContinue
    }
} | Select-Object -First 1
if (-not $server) { throw 'Packaged LibraryServer.exe not found.' }
$env:QT_FORCE_STDERR_LOGGING = '1'
$env:DB_USER = 'root'
$secure = Read-Host 'Enter your MySQL root password' -AsSecureString
$env:DB_PASSWORD = [System.Net.NetworkCredential]::new('', $secure).Password
& $server.FullName --init
if ($LASTEXITCODE -ne 0) { exit 1 }
if ($SeedDemo) {
    & $server.FullName --seed
    if ($LASTEXITCODE -ne 0) { exit 1 }
}
Write-Host 'Save any new library passwords printed above. Keep this window open.'
& $server.FullName
exit $LASTEXITCODE

