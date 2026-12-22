$ErrorActionPreference = 'Stop'
$connected = @(Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway } |
    ForEach-Object { $_.InterfaceIndex })
$choices = @(Get-NetIPAddress -AddressFamily IPv4 -AddressState Preferred |
    Where-Object { $_.InterfaceIndex -in $connected -and $_.IPAddress -notlike '169.254.*' })
if (!$choices.Count) { throw 'Connect the PC to Wi-Fi or a phone hotspot and retry.' }
$ip = $choices[0].IPAddress
if ($choices.Count -gt 1) {
    $choices | ForEach-Object { Write-Host ($_.InterfaceAlias + '  ' + $_.IPAddress) }
    $ip = Read-Host 'Choose the IPv4 address on the same network as your phone'
    if ($ip -notin $choices.IPAddress) { throw 'Choose an address from the displayed list.' }
}
$dir = Join-Path $env:LOCALAPPDATA "CampusLibrary\tls-$ip"
New-Item -ItemType Directory -Force $dir | Out-Null
$key = Join-Path $dir 'key.pem'
$cert = Join-Path $dir 'cert.pem'
if (!(Test-Path $cert) -or !(Test-Path $key)) {
    & openssl req -config NUL -x509 -newkey rsa:2048 -nodes -days 365 -subj "/CN=Campus Library" -addext "subjectAltName=IP:$ip" -keyout $key -out $cert
    if ($LASTEXITCODE) { throw 'Certificate generation failed' }
}
& openssl x509 -in $cert -noout -fingerprint -sha256
$config = Get-ChildItem -LiteralPath $PSScriptRoot -Directory |
    ForEach-Object { Join-Path $_.FullName 'library-ports.json' } |
    Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if ($config) { $env:LIBRARY_PORT = (Get-Content -Raw -LiteralPath $config | ConvertFrom-Json).tcp }
& node (Join-Path $PSScriptRoot 'mobile\gateway.mjs') $ip $dir
exit $LASTEXITCODE
