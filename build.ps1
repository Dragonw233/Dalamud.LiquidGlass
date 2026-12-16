param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",

    [switch]$UseGlobalDalamud
)

$ErrorActionPreference = "Stop"
$WorkspaceRoot = $PSScriptRoot

Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host " LiquidGlass UI Engine - Hybrid x64 Build ($Configuration)" -ForegroundColor Cyan
Write-Host "==========================================================" -ForegroundColor Cyan

# 将构建期临时目录重定向至 E 盘 build/tmp，确保 C 盘零缓存写入
$BuildDir = Join-Path $WorkspaceRoot "build"
$LocalTmp = Join-Path $BuildDir "tmp"
New-Item -ItemType Directory -Force -Path $LocalTmp | Out-Null
$env:TEMP = $LocalTmp
$env:TMP  = $LocalTmp

# ---------------------------------------------------------------------------
# 1. 优先加载工作区 E 盘便携工具链 (.toolchain)，否则回退至系统级 VS2022 + CMake
# ---------------------------------------------------------------------------
$PortableToolchain = Join-Path $WorkspaceRoot ".toolchain"
$PortableSetupBat  = Join-Path $PortableToolchain "msvc\setup_x64.bat"
$PortableCMake     = Join-Path $PortableToolchain "cmake\bin\cmake.exe"
$PortableNinja     = Join-Path $PortableToolchain "ninja\ninja.exe"

if ((Test-Path $PortableSetupBat) -and (Test-Path $PortableCMake) -and (Test-Path $PortableNinja)) {
    Write-Host "[1/2] Using Portable E: x64 MSVC + Ninja + CMake Toolchain" -ForegroundColor Green

    # 解析 setup_x64.bat 导出的环境变量 (INCLUDE, LIB, PATH, VCToolsInstallDir 等)
    $envLines = cmd.exe /c "`"$PortableSetupBat`" && set"
    foreach ($line in $envLines) {
        if ($line -match "^([^=]+)=(.*)$") {
            [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
        }
    }

    $ninjaDir = Split-Path -Parent $PortableNinja
    $env:PATH = "$ninjaDir;$env:PATH"

    $ninjaBuildDir = Join-Path $BuildDir "ninja-$($Configuration.ToLowerInvariant())"
    & $PortableCMake -S $WorkspaceRoot -B $ninjaBuildDir -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$PortableNinja" `
        "-DCMAKE_BUILD_TYPE=$Configuration" `
        "-DCMAKE_CXX_COMPILER=cl.exe" `
        "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$BuildDir/bin/$Configuration" `
        "-DCMAKE_LIBRARY_OUTPUT_DIRECTORY=$BuildDir/bin/$Configuration" `
        "-DCMAKE_ARCHIVE_OUTPUT_DIRECTORY=$BuildDir/lib/$Configuration"
    if ($LASTEXITCODE -ne 0) { throw "CMake (Ninja) configure failed with exit code $LASTEXITCODE." }

    & $PortableCMake --build $ninjaBuildDir --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake (Ninja) build failed with exit code $LASTEXITCODE." }
}
else {
    function Resolve-SystemCMake {
        $cmd = Get-Command cmake -ErrorAction SilentlyContinue
        if ($cmd) { return $cmd.Source }
        $candidates = @(
            "C:\Program Files\CMake\bin\cmake.exe",
            "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
            "C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
            "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
        )
        foreach ($c in $candidates) { if (Test-Path $c) { return $c } }
        return $null
    }

    $sysCMake = Resolve-SystemCMake
    if (-not $sysCMake) {
        throw "Neither portable .toolchain nor system CMake/VS2022 C++ toolchain was found."
    }

    Write-Host "[1/2] Building C++20 DX11 Engine via system CMake: $sysCMake" -ForegroundColor Green
    $vsBuildDir = Join-Path $BuildDir "vs-x64"
    & $sysCMake -S $WorkspaceRoot -B $vsBuildDir -A x64
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }

    & $sysCMake --build $vsBuildDir --config $Configuration --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed with exit code $LASTEXITCODE." }
}

# ---------------------------------------------------------------------------
# 2. 先将新编译出的 LiquidGlassEngine.dll 同步至插件输出目录（确保 Dalamud 热重载触发前原生 DLL 已就位）
# ---------------------------------------------------------------------------
$finalOutDir = Join-Path $WorkspaceRoot "managed\Dalamud.LiquidGlass\bin\x64\$Configuration"
New-Item -ItemType Directory -Force -Path $finalOutDir | Out-Null
$builtNativeDll = Join-Path $BuildDir "bin\$Configuration\LiquidGlassEngine.dll"
$destNativeDll  = Join-Path $finalOutDir "LiquidGlassEngine.dll"
if (Test-Path $builtNativeDll) {
    $needsCopy = $true
    if (Test-Path $destNativeDll) {
        $srcHash = (Get-FileHash $builtNativeDll -Algorithm SHA256).Hash
        $dstHash = (Get-FileHash $destNativeDll -Algorithm SHA256).Hash
        if ($srcHash -eq $dstHash) {
            $needsCopy = $false
        }
    }

    if ($needsCopy) {
        try {
            Copy-Item -Force $builtNativeDll $destNativeDll
        }
        catch {
            # 若旧版未启用 Shadow-Copy 的 DLL 仍被映射，利用 NTFS Move-Item 将旧映射重命名至 .native_shadow 后写入新 DLL
            $shadowDir = Join-Path $finalOutDir ".native_shadow"
            New-Item -ItemType Directory -Force -Path $shadowDir | Out-Null
            $retiredPath = Join-Path $shadowDir "retired_$([DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()).dll"
            Move-Item -Force $destNativeDll $retiredPath
            Copy-Item -Force $builtNativeDll $destNativeDll
        }
    }
}

# ---------------------------------------------------------------------------
# 3. 查找 .NET 10+ SDK 并构建 Dalamud.LiquidGlass.csproj
# ---------------------------------------------------------------------------
function Resolve-DotnetExe {
    $userDotnet = Join-Path $env:USERPROFILE ".dotnet\dotnet.exe"
    if (Test-Path $userDotnet) {
        $ver = & $userDotnet --version 2>$null
        if ($ver -match "^10\.") { return $userDotnet }
    }
    $cmd = Get-Command dotnet -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw ".NET SDK (dotnet.exe) not found."
}

$dotnetExe = Resolve-DotnetExe
$csproj = Join-Path $WorkspaceRoot "managed\Dalamud.LiquidGlass\Dalamud.LiquidGlass.csproj"
$useCn = if ($UseGlobalDalamud) { "false" } else { "true" }

Write-Host "[2/2] Building C# Dalamud Plugin (Dalamud.LiquidGlass.dll) via: $dotnetExe" -ForegroundColor Green
& $dotnetExe build $csproj -c $Configuration -p:Platform=x64 -p:Use_Dalamud_CN=$useCn

if ($LASTEXITCODE -ne 0) {
    throw "dotnet build failed with exit code $LASTEXITCODE."
}

# ---------------------------------------------------------------------------
# 4. 按白名单重建插件 zip：运行期生成的 .native_shadow 等临时文件不属于发行包。
#    DalamudPackager 会打包输出目录中的全部文件；若游戏正在运行，被映射的
#    原生副本可能无法删除而混入 latest.zip，因此发布前按白名单重新生成 zip。
# ---------------------------------------------------------------------------
$packageZip = Join-Path $finalOutDir "Dalamud.LiquidGlass\latest.zip"
if (Test-Path $packageZip) {
    $stageDir = Join-Path $BuildDir "package\Dalamud.LiquidGlass"
    if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
    New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

    $packageFiles = @(
        "Dalamud.LiquidGlass.dll",
        "LiquidGlassEngine.dll",
        "Dalamud.LiquidGlass.json",
        "Dalamud.LiquidGlass.deps.json"
    )
    foreach ($name in $packageFiles) {
        $src = Join-Path $finalOutDir $name
        if (-not (Test-Path $src)) { throw "Package file missing: $src" }
        Copy-Item -Force $src (Join-Path $stageDir $name)
    }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $stagedZip = Join-Path $BuildDir "package\latest.zip"
    if (Test-Path $stagedZip) { Remove-Item -Force $stagedZip }
    [System.IO.Compression.ZipFile]::CreateFromDirectory($stageDir, $stagedZip)
    Copy-Item -Force $stagedZip $packageZip
    Write-Host "Repackaged clean plugin zip: $packageZip" -ForegroundColor Green
}

Write-Host "`nHybrid Build Succeeded! Output artifacts in ${finalOutDir}:" -ForegroundColor Cyan
Get-ChildItem $finalOutDir | Where-Object { $_.Name -in @("LiquidGlassEngine.dll", "Dalamud.LiquidGlass.dll", "Dalamud.LiquidGlass.json") } |
    Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize
