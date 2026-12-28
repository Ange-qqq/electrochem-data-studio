# 打包 Windows 发布 zip（单 exe + web + 示例数据 + 文档），输出到 out\
# 用法：powershell -ExecutionPolicy Bypass -File scripts\package.ps1
param(
  [string]$OutDir = ""
)
$ErrorActionPreference = "Stop"

$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($OutDir)) { $OutDir = Join-Path $root "out" }
$exe = Join-Path $root "build\eds.exe"
if (-not (Test-Path $exe)) { throw "未找到 build\eds.exe，请先运行 scripts\build.bat" }

$verOut = (& $exe --version).Trim()
$ver = ($verOut -split "\s+")[-1]
$name = "electrochem-data-studio-$ver-win64"
$stage = Join-Path $OutDir "_stage\$name"
$zip = Join-Path $OutDir "$name.zip"

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
if (Test-Path (Join-Path $OutDir "_stage")) { Remove-Item -Recurse -Force (Join-Path $OutDir "_stage") }
New-Item -ItemType Directory -Force -Path $stage | Out-Null

Copy-Item $exe $stage
Copy-Item (Join-Path $root "start.bat") $stage
Copy-Item (Join-Path $root "README.md") $stage
Copy-Item (Join-Path $root "LICENSE") $stage
Copy-Item -Recurse (Join-Path $root "web") (Join-Path $stage "web")
Copy-Item -Recurse (Join-Path $root "examples") (Join-Path $stage "examples")
New-Item -ItemType Directory -Force -Path (Join-Path $stage "docs") | Out-Null
foreach ($f in @("scope.md", "references.md", "demo-script.md")) {
  $src = Join-Path $root "docs\$f"
  if (Test-Path $src) { Copy-Item $src (Join-Path $stage "docs") }
}
$shots = Join-Path $root "docs\screenshots"
if (Test-Path $shots) { Copy-Item -Recurse $shots (Join-Path $stage "docs\screenshots") }

if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
Remove-Item -Recurse -Force (Join-Path $OutDir "_stage")

$size = (Get-Item $zip).Length
Write-Host "[EDS] 已生成 $zip ($([math]::Round($size / 1MB, 2)) MB)"
