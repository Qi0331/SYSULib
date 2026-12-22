$ErrorActionPreference = 'Stop'
$mysql = Join-Path $env:ProgramFiles 'MySQL\MySQL Server 8.0\bin\mysql.exe'
if (!(Test-Path -LiteralPath $mysql)) { throw 'MySQL 8.0 client not found.' }
$name = (Read-Host 'Library account to reset (admin, reader1, reader2, reader3)').Trim()
if ($name -cnotin @('admin','reader1','reader2','reader3')) { throw 'Unknown demo account.' }
function Read-Secret([string]$prompt) {
    $secure = Read-Host $prompt -AsSecureString
    try { return [Net.NetworkCredential]::new('', $secure).Password } finally { $secure.Dispose() }
}
$new = Read-Secret 'New library password'
if (!$new -or $new.Trim() -cne $new -or $new.Length -gt 128) { throw 'Use 1-128 characters without leading or trailing spaces.' }
if ($new -cne (Read-Secret 'Repeat new library password')) { throw 'Passwords do not match.' }
$salt = New-Object byte[] 16
$rng = [Security.Cryptography.RandomNumberGenerator]::Create()
try { $rng.GetBytes($salt) } finally { $rng.Dispose() }
$kdf = [Security.Cryptography.Rfc2898DeriveBytes]::new($new,$salt,300000,[Security.Cryptography.HashAlgorithmName]::SHA256)
try { $hash = [BitConverter]::ToString(($salt + $kdf.GetBytes(32))).Replace('-','').ToLowerInvariant() } finally { $kdf.Dispose() }
Write-Host 'At Enter password, enter your MySQL root password.'
$sql = "UPDATE users SET password_hash='$hash' WHERE name='$name'; SELECT ROW_COUNT();"
$result = & $mysql --no-defaults --protocol=TCP --host=127.0.0.1 --port=3306 --user=root --password --batch --skip-column-names campus_library "--execute=$sql"
if ($LASTEXITCODE -ne 0) { throw 'Reset failed. Check MySQL and the root password.' }
if ($result -ne '1') { throw 'Account not found.' }
Write-Host "Password updated for $name. You can now sign in."
