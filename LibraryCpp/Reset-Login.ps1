$ErrorActionPreference = 'Stop'

function Read-Secret([string]$prompt) {
    $secure = Read-Host $prompt -AsSecureString
    try { return [Net.NetworkCredential]::new('', $secure).Password } finally { $secure.Dispose() }
}

function Find-LibraryServer {
    if ((Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Qt6Core.dll')) -and
        (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'LibraryServer.exe'))) {
        return Get-Item -LiteralPath (Join-Path $PSScriptRoot 'LibraryServer.exe')
    }
    return Get-ChildItem -LiteralPath $PSScriptRoot -Directory -ErrorAction SilentlyContinue | ForEach-Object {
        if (Test-Path -LiteralPath (Join-Path $_.FullName 'Qt6Core.dll')) {
            Get-Item -LiteralPath (Join-Path $_.FullName 'LibraryServer.exe') -ErrorAction SilentlyContinue
        }
    } | Select-Object -First 1
}

function Resolve-MysqlFromBinary([string]$exePath) {
    if ([string]::IsNullOrWhiteSpace($exePath)) { return $null }
    $clean = $exePath.Trim().Trim('"')
    if (Test-Path -LiteralPath $clean -PathType Leaf) {
        $dir = Split-Path -Parent $clean
        $candidate = Join-Path $dir 'mysql.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
    }
    return $null
}

function Find-MySqlClient {
    # 1. Explicit environment variable override
    if ($env:MYSQL_EXE -and (Test-Path -LiteralPath $env:MYSQL_EXE -PathType Leaf)) {
        return $env:MYSQL_EXE
    }

    # 2. System PATH
    $cmd = Get-Command mysql.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd -and (Test-Path -LiteralPath $cmd.Source -PathType Leaf)) {
        return $cmd.Source
    }

    # 3. Running mysqld process (works for portable / desktop-extracted MySQL)
    try {
        $procs = Get-CimInstance Win32_Process -Filter "Name='mysqld.exe'" -ErrorAction SilentlyContinue
        foreach ($p in $procs) {
            $found = Resolve-MysqlFromBinary $p.ExecutablePath
            if ($found) { return $found }
        }
    } catch {}

    # 4. Registered Windows MySQL service path
    try {
        $svcs = Get-CimInstance Win32_Service -Filter "Name LIKE '%mysql%'" -ErrorAction SilentlyContinue
        foreach ($s in $svcs) {
            if ($s.PathName -match '^"([^"]+)"' -or $s.PathName -match '^(\S+)') {
                $found = Resolve-MysqlFromBinary $Matches[1]
                if ($found) { return $found }
            }
        }
    } catch {}

    # 5. Common install / portable locations (Program Files, drive roots, Desktop, Downloads)
    $patterns = [System.Collections.Generic.List[string]]::new()
    if ($env:ProgramFiles) {
        $patterns.Add((Join-Path $env:ProgramFiles 'MySQL\MySQL Server *\bin\mysql.exe'))
    }
    if (${env:ProgramFiles(x86)}) {
        $patterns.Add((Join-Path ${env:ProgramFiles(x86)} 'MySQL\MySQL Server *\bin\mysql.exe'))
    }
    foreach ($root in @('C:\mysql*\bin\mysql.exe', 'D:\mysql*\bin\mysql.exe', 'E:\mysql*\bin\mysql.exe')) {
        $patterns.Add($root)
    }
    if ($env:USERPROFILE) {
        $patterns.Add((Join-Path $env:USERPROFILE 'Desktop\*mysql*\bin\mysql.exe'))
        $patterns.Add((Join-Path $env:USERPROFILE 'Desktop\*mysql*\*\bin\mysql.exe'))
        $patterns.Add((Join-Path $env:USERPROFILE 'Downloads\*mysql*\bin\mysql.exe'))
        $patterns.Add((Join-Path $env:USERPROFILE 'Downloads\*mysql*\*\bin\mysql.exe'))
    }
    foreach ($pat in $patterns) {
        if ([string]::IsNullOrWhiteSpace($pat)) { continue }
        $hit = Get-ChildItem -Path $pat -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }

    # 6. Interactive fallback: ask user to paste path
    Write-Host 'Could not locate mysql.exe automatically.'
    $manual = (Read-Host 'Enter full path to mysql.exe (or its bin folder)').Trim().Trim('"')
    if ($manual) {
        if (Test-Path -LiteralPath $manual -PathType Container) {
            $manual = Join-Path $manual 'mysql.exe'
        }
        if (Test-Path -LiteralPath $manual -PathType Leaf) {
            return $manual
        }
    }
    return $null
}

$name = (Read-Host 'Library account to reset (e.g. admin, reader1, reader2, reader3)').Trim()
if (!$name -or $name.Length -gt 64) { throw 'Use a valid account name (1-64 characters).' }

$new = Read-Secret 'New library password'
if (!$new -or $new.Trim() -cne $new -or $new.Length -gt 128) {
    throw 'Use 1-128 characters without leading or trailing spaces.'
}
if ($new -cne (Read-Secret 'Repeat new library password')) {
    throw 'Passwords do not match.'
}

# Primary path: reuse packaged LibraryServer.exe via Qt ODBC (no mysql.exe needed)
$server = Find-LibraryServer
if ($server) {
    $env:QT_FORCE_STDERR_LOGGING = '1'
    if ([string]::IsNullOrWhiteSpace($env:DB_USER)) { $env:DB_USER = 'root' }
    $env:DB_PASSWORD = Read-Secret 'Enter your MySQL root password'
    $env:LIB_RESET_USER = $name
    $env:LIB_RESET_PASSWORD = $new
    try {
        & $server.FullName --reset-password
        if ($LASTEXITCODE -ne 0) {
            throw 'Reset failed. Check MySQL service, ODBC driver, and the root password.'
        }
    } finally {
        Remove-Item Env:DB_PASSWORD -ErrorAction SilentlyContinue
        Remove-Item Env:LIB_RESET_USER -ErrorAction SilentlyContinue
        Remove-Item Env:LIB_RESET_PASSWORD -ErrorAction SilentlyContinue
    }
    exit 0
}

# Fallback path: use auto-discovered mysql.exe (when running from source without packaged exe)
if ($name -notmatch '^[A-Za-z0-9_.\-@]{1,64}$') {
    throw 'Account name contains unsupported characters for mysql CLI fallback.'
}
$mysql = Find-MySqlClient
if (!$mysql) { throw 'MySQL client (mysql.exe) not found.' }
Write-Host "Using MySQL client: $mysql"

$salt = New-Object byte[] 16
$rng = [Security.Cryptography.RandomNumberGenerator]::Create()
try { $rng.GetBytes($salt) } finally { $rng.Dispose() }
$kdf = [Security.Cryptography.Rfc2898DeriveBytes]::new($new, $salt, 300000, [Security.Cryptography.HashAlgorithmName]::SHA256)
try { $hash = [BitConverter]::ToString(($salt + $kdf.GetBytes(32))).Replace('-', '').ToLowerInvariant() } finally { $kdf.Dispose() }

$dbHost = if ([string]::IsNullOrWhiteSpace($env:DB_HOST)) { '127.0.0.1' } else { $env:DB_HOST }
$dbPort = if ([string]::IsNullOrWhiteSpace($env:DB_PORT)) { '3306' } else { $env:DB_PORT }
$dbUser = if ([string]::IsNullOrWhiteSpace($env:DB_USER)) { 'root' } else { $env:DB_USER }

Write-Host "At Enter password, enter your MySQL ($dbUser) password."
$sql = "SELECT COUNT(*) FROM users WHERE name='$name'; UPDATE users SET password_hash='$hash' WHERE name='$name';"
$result = & $mysql --no-defaults --protocol=TCP "--host=$dbHost" "--port=$dbPort" "--user=$dbUser" --password --batch --skip-column-names campus_library "--execute=$sql"
if ($LASTEXITCODE -ne 0) { throw 'Reset failed. Check MySQL and the root password.' }
$foundCount = ($result | Select-Object -First 1)
if ("$foundCount".Trim() -ne '1') { throw "Account not found: $name" }
Write-Host "Password updated for $name. You can now sign in."
