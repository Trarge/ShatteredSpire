<#
.SYNOPSIS
    ShatteredSpire 一键构建脚本（Windows / Visual Studio）。

.DESCRIPTION
    configure -> build -> (可选) 运行。

    版本策略：
      * 引擎版本     由 CMakeLists.txt 钉死（SP_COCOS2DX_VERSION）并与 coco2d-x/.engine-version 校验；
      * CMake 最低版 由 CMakeLists.txt 断言；
      * 目标平台     固定 Win32 (x86)，CMakeLists.txt 会对 64 位配置直接报错；
      * VS 生成器    不写死 —— 默认交给 CMake 选择（CMake 会挑已安装的最新 VS），
                     需要时可用 -Generator 覆盖。

.EXAMPLE
    .\build.ps1                                      # 默认生成器，Release 构建
    .\build.ps1 -Config Debug                        # Debug 构建
    .\build.ps1 -Clean                               # 删掉 build/ 后重新 configure
    .\build.ps1 -Run                                 # 构建后启动
    .\build.ps1 -Generator "Visual Studio 17 2022"   # 手动指定生成器
#>
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Config = 'Release',
    [switch]$Run,
    [switch]$Clean,
    [string]$BuildDir = 'build',
    [string]$Generator = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

# ---------------------------------------------------------------- 环境守卫
if (-not (Test-Path (Join-Path $root 'coco2d-x\cocos\CMakeLists.txt'))) {
    throw "coco2d-x 引擎不存在，请先运行: python tools\bootstrap-engine.py"
}

function Get-EngineVersion {
    $marker = Join-Path $root 'coco2d-x\.engine-version'
    if (Test-Path $marker) {
        $line = Get-Content $marker | Where-Object { $_ -match '^engine=' } | Select-Object -First 1
        if ($line) { return ($line -replace '^engine=', '').Trim() }
    }
    return 'unknown'
}

# CMake 在 --help 里用 "*" 标出「本机默认生成器」，它就是已安装的最新 VS
function Get-DefaultGenerator {
    $help = & cmake --help 2>$null
    foreach ($line in $help) {
        if ($line -match '^\*\s*(Visual Studio [\d ]+\d{4})\s+=') { return $Matches[1].Trim() }
    }
    foreach ($line in $help) {
        if ($line -match '^\s*(Visual Studio [\d ]+\d{4})\s+=') { return $Matches[1].Trim() }
    }
    return ''
}

$cmakeVersion = ((& cmake --version 2>$null) | Select-Object -First 1) -replace '^cmake version ', ''
$generatorDesc = if ($Generator) { "$Generator  (由 -Generator 指定)" } else { "$(Get-DefaultGenerator)  (CMake 默认)" }

Write-Host '== 环境 ==' -ForegroundColor Cyan
Write-Host "   engine    : cocos2d-x $(Get-EngineVersion)   [由 CMakeLists.txt 校验]"
Write-Host "   cmake     : $cmakeVersion"
Write-Host "   generator : $generatorDesc"
Write-Host "   platform  : Win32   config: $Config"

# ---------------------------------------------------------------- configure
if ($Clean -and (Test-Path $BuildDir)) {
    Write-Host "== clean: 删除 $BuildDir ==" -ForegroundColor Yellow
    Remove-Item -Recurse -Force $BuildDir
}

$cache = Join-Path $BuildDir 'CMakeCache.txt'
if (Test-Path $cache) {
    # 已配置过：只在显式指定 -Generator 且与缓存不一致时提示（否则交给 CMake 判断）
    if ($Generator) {
        $cachedGenerator = (Select-String -Path $cache -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' |
                            Select-Object -First 1).Matches.Groups[1].Value
        if ($cachedGenerator -and $cachedGenerator -ne $Generator) {
            throw "构建目录已由 '$cachedGenerator' 配置，与本次指定的 '$Generator' 不一致。请加 -Clean 重建，或不传 -Generator 沿用原配置。"
        }
    }
}
else {
    Write-Host '== configure ==' -ForegroundColor Cyan
    $cmakeArgs = @('-S', '.', '-B', $BuildDir, '-A', 'Win32')
    if ($Generator) { $cmakeArgs += @('-G', $Generator) }
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw "configure 失败 (exit $LASTEXITCODE)" }
}

$actualGenerator = (Select-String -Path $cache -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' |
                    Select-Object -First 1).Matches.Groups[1].Value
Write-Host "   -> 实际使用生成器: $actualGenerator"

# ---------------------------------------------------------------- build
Write-Host "== build ($Config) ==" -ForegroundColor Cyan
& cmake --build $BuildDir --config $Config --target ShatteredSpire
if ($LASTEXITCODE -ne 0) { throw "构建失败 (exit $LASTEXITCODE)" }

$exe = Join-Path $root "$BuildDir\bin\ShatteredSpire\$Config\ShatteredSpire.exe"
if (-not (Test-Path $exe)) { throw "构建成功但未找到产物：$exe" }
Write-Host "== ok: $exe" -ForegroundColor Green

if ($Run) {
    Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe)
}
