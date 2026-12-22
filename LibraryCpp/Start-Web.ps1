param([switch]$SeedDemo)
$ErrorActionPreference = 'Stop'
$env:LIB_BIND = 'any'
& (Join-Path $PSScriptRoot 'Start-Library.ps1') -SeedDemo:$SeedDemo
