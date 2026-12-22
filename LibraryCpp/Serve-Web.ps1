param([switch]$Lan,[int]$Port = 8899)

$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot 'LibraryWeb'
if (-not (Test-Path $root)) { $root = Join-Path (Split-Path $PSScriptRoot) 'LibraryWeb' }
if (-not (Test-Path $root)) { throw '缺少 LibraryWeb 目录，请把本脚本放在与 LibraryWeb 同级的目录。' }

$prefix = if ($Lan) { "http://+:$Port/" } else { "http://127.0.0.1:$Port/" }
$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add($prefix)
try {
    $listener.Start()
} catch {
    Write-Host "监听 $prefix 失败。" -ForegroundColor Yellow
    Write-Host '如果要用 -Lan 让手机访问，请用管理员身份运行本脚本。' -ForegroundColor Yellow
    exit 1
}

Write-Host ''
Write-Host "网页已启动：http://127.0.0.1:$Port/index.html"
if ($Lan) { Write-Host "手机访问：找到本机局域网 IP，打开 http://<IP>:$Port/index.html" }
Write-Host '保持本窗口打开，Ctrl+C 停止。'
Write-Host ''

$types = @{
    '.html' = 'text/html; charset=utf-8'
    '.css'  = 'text/css; charset=utf-8'
    '.js'   = 'application/javascript; charset=utf-8'
    '.svg'  = 'image/svg+xml'
    '.png'  = 'image/png'
    '.jpg'  = 'image/jpeg'
    '.ico'  = 'image/x-icon'
}

while ($listener.IsListening) {
    $ctx = $listener.GetContext()
    try {
        $path = $ctx.Request.Url.LocalPath
        if ($path -eq '/' -or $path -eq '') { $path = '/index.html' }
        $file = [IO.Path]::GetFullPath((Join-Path $root ($path.TrimStart('/'))))
        if ((Test-Path $file -PathType Leaf) -and $file.StartsWith(([IO.Path]::GetFullPath($root) + [IO.Path]::DirectorySeparatorChar), [StringComparison]::OrdinalIgnoreCase)) {
            $bytes = [IO.File]::ReadAllBytes($file)
            if ($path -eq '/assets/js/api.js') {
                $config = Get-ChildItem -LiteralPath $PSScriptRoot -Directory |
                    ForEach-Object { Join-Path $_.FullName 'library-ports.json' } |
                    Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
                if ($config) {
                    $apiPort = [int](Get-Content -Raw -LiteralPath $config | ConvertFrom-Json).http
                    $bytes = [Text.Encoding]::UTF8.GetBytes("window.libraryHttpPort=$apiPort;" + [Text.Encoding]::UTF8.GetString($bytes))
                }
            }
            $ext = [IO.Path]::GetExtension($file).ToLower()
            $ctx.Response.ContentType = if ($types.ContainsKey($ext)) { $types[$ext] } else { 'application/octet-stream' }
            # 本地演示：禁用缓存，改完 CSS/JS 刷新即可看到最新效果
            $ctx.Response.Headers['Cache-Control'] = 'no-store'
            $ctx.Response.ContentLength64 = $bytes.Length
            $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } else {
            $ctx.Response.StatusCode = 404
            $msg = [Text.Encoding]::UTF8.GetBytes('404 Not Found')
            $ctx.Response.OutputStream.Write($msg, 0, $msg.Length)
        }
    } catch {
        $ctx.Response.StatusCode = 500
    } finally {
        $ctx.Response.Close()
    }
}
