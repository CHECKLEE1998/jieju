#Requires -Version 5.1
[CmdletBinding()]
param(
    [string]$QtDir = $env:JIEJU_QT_DIR,
    [string]$OcrDir = $env:JIEJU_OCR_RUNTIME_DIR,
    [switch]$Installer
)

$ErrorActionPreference = 'Stop'
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    throw '请在 Windows 上运行此脚本。'
}

function Read-CMakeCache([string]$Path) {
    $values = @{}
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        foreach ($line in Get-Content -LiteralPath $Path -Encoding UTF8) {
            if ($line -match '^([A-Za-z0-9_]+):[^=]+=(.*)$') {
                $values[$Matches[1]] = $Matches[2]
            }
        }
    }
    return $values
}

function Invoke-BuildTool([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$(Split-Path -Leaf $Executable) 执行失败，退出码 $LASTEXITCODE。"
    }
}

$projectDir = $PSScriptRoot
$baseCache = Read-CMakeCache (Join-Path $projectDir 'build/CMakeCache.txt')
$buildDir = Join-Path $projectDir 'build/windows-package'
$archivePath = Join-Path $projectDir 'Jieju-Windows-x64.zip'
$setupPath = Join-Path $projectDir 'Jieju-Windows-x64-Setup.exe'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsPath = if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
    & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
        Select-Object -First 1
}
$bundledCMake = if ($vsPath) {
    Join-Path $vsPath 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
}
$cmakeOnPath = Get-Command cmake.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
$cmake = @($baseCache['CMAKE_COMMAND'], $bundledCMake, $cmakeOnPath.Source) |
    Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
if (!$cmake) {
    throw '找不到 CMake。请安装 Visual Studio 的「使用 C++ 的桌面开发」工作负载，或将 CMake 加入 PATH。'
}

if (!$QtDir) {
    $cachedQtConfig = $baseCache['Qt6_DIR']
    $cachedQt = if ($cachedQtConfig -and (Test-Path -LiteralPath $cachedQtConfig -PathType Container)) {
        (Get-Item -LiteralPath $cachedQtConfig).Parent.Parent.Parent.FullName
    }
    $qtDeployOnPath = Get-Command windeployqt.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $pathQt = if ($qtDeployOnPath) { Split-Path -Parent (Split-Path -Parent $qtDeployOnPath.Source) }
    $QtDir = @($cachedQt, $env:QTDIR, $pathQt) | Where-Object {
        $_ -and (Test-Path -LiteralPath (Join-Path $_ 'bin/windeployqt.exe') -PathType Leaf)
    } | Select-Object -First 1
}
if (!$QtDir -or !(Test-Path -LiteralPath (Join-Path $QtDir 'bin/windeployqt.exe') -PathType Leaf)) {
    throw '找不到 Qt 6 MSVC x64 套件。请用 -QtDir 指定包含 bin/windeployqt.exe 的套件目录。'
}
$QtDir = (Resolve-Path -LiteralPath $QtDir).ProviderPath

if (!$OcrDir) {
    $distDir = Join-Path $projectDir 'dist'
    $bundledOcr = if (Test-Path -LiteralPath $distDir -PathType Container) {
        Get-ChildItem -LiteralPath $distDir -Directory | Sort-Object LastWriteTime -Descending |
            ForEach-Object { Join-Path $_.FullName 'ocr' }
    }
    $OcrDir = (@($baseCache['JIEJU_OCR_RUNTIME_DIR']) + @($bundledOcr)) | Where-Object {
        $_ -and (Test-Path -LiteralPath (Join-Path $_ 'tesseract.exe') -PathType Leaf)
    } | Select-Object -First 1
}
foreach ($file in @('tesseract.exe', 'tessdata/chi_sim.traineddata', 'tessdata/eng.traineddata')) {
    if (!$OcrDir -or !(Test-Path -LiteralPath (Join-Path $OcrDir $file) -PathType Leaf)) {
        throw "OCR 运行目录缺少 $file。请用 -OcrDir 指定完整的 Tesseract 运行目录。"
    }
}
$OcrDir = (Resolve-Path -LiteralPath $OcrDir).ProviderPath

[void][IO.Directory]::CreateDirectory($buildDir)
$buildDir = (Resolve-Path -LiteralPath $buildDir).ProviderPath
try {
    $buildLock = [IO.File]::Open((Join-Path $buildDir 'package.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
} catch [IO.IOException] {
    throw '无法锁定打包目录。请确认没有另一个打包脚本正在使用它。'
}
$id = [guid]::NewGuid().ToString('N')
$stage = Join-Path $buildDir "stage-$id"
$payload = Join-Path $stage 'Jieju'
$temporaryZip = Join-Path $projectDir ".Jieju-Windows-x64-$id.tmp"
$temporarySetup = Join-Path $stage 'Jieju-Windows-x64-Setup.exe'
$originalPath = $env:Path
try {
    $env:Path = "$(Join-Path $QtDir 'bin');$originalPath"
    Write-Host '正在构建截居 Windows x64 Release…'
    Invoke-BuildTool $cmake @('-S', $projectDir, '-B', $buildDir, '-A', 'x64',
        "-DCMAKE_PREFIX_PATH=$QtDir", '-DBUILD_TESTING=OFF', '-DJIEJU_OCR_RUNTIME_DIR=')
    Invoke-BuildTool $cmake @('--build', $buildDir, '--config', 'Release', '--target', 'Jieju', '--parallel')

    [void][IO.Directory]::CreateDirectory($payload)
    $executable = Join-Path $payload 'Jieju.exe'
    Copy-Item -LiteralPath (Join-Path $buildDir 'Release/Jieju.exe') -Destination $executable
    Invoke-BuildTool (Join-Path $QtDir 'bin/windeployqt.exe') @('--release', '--no-translations', '--no-compiler-runtime',
        '--no-opengl-sw', '--no-system-d3d-compiler', '--include-plugins', 'qschannelbackend', $executable)
    Copy-Item -LiteralPath $OcrDir -Destination (Join-Path $payload 'ocr') -Recurse
    foreach ($notice in @('LICENSE', 'THIRD-PARTY-NOTICES.md', 'licenses')) {
        Copy-Item -LiteralPath (Join-Path $projectDir $notice) -Destination $payload -Recurse
    }
    $qtVersion = & (Join-Path $QtDir 'bin/qmake.exe') -query QT_VERSION
    if ($LASTEXITCODE -ne 0 -or $qtVersion -notmatch '^\d+\.\d+\.\d+$') {
        throw '无法读取用于发布的 Qt 版本。'
    }
    $qtFamily = $qtVersion.Substring(0, $qtVersion.LastIndexOf('.'))
    Add-Content -LiteralPath (Join-Path $payload 'THIRD-PARTY-NOTICES.md') -Encoding UTF8 -Value (
        "`n本包使用 Qt $qtVersion。对应源代码 https://download.qt.io/archive/qt/$qtFamily/$qtVersion/submodules/"
    )

    $packageCache = Read-CMakeCache (Join-Path $buildDir 'CMakeCache.txt')
    $compilerPath = $packageCache['CMAKE_GENERATOR_INSTANCE']
    if (!$compilerPath) { $compilerPath = $vsPath }
    $crt = if ($compilerPath) {
        $redist = Join-Path $compilerPath 'VC/Redist/MSVC'
        if (Test-Path -LiteralPath $redist -PathType Container) {
            Get-ChildItem -LiteralPath $redist -Directory | Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
                Sort-Object { [version]$_.Name } -Descending | ForEach-Object {
                    $x64 = Join-Path $_.FullName 'x64'
                    if (Test-Path -LiteralPath $x64 -PathType Container) {
                        Get-ChildItem -LiteralPath $x64 -Directory -Filter 'Microsoft.VC*.CRT'
                    }
                } | Select-Object -First 1
        }
    }
    if (!$crt) { throw '找不到 Visual Studio 的 x64 VC++ 运行库，无法生成可直接运行的 ZIP。' }
    Get-ChildItem -LiteralPath $crt.FullName -File -Filter '*.dll' | Copy-Item -Destination $payload

    foreach ($file in @('Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Network.dll',
            'platforms/qwindows.dll', 'tls/qschannelbackend.dll',
            'vcruntime140.dll', 'msvcp140.dll', 'ocr/tesseract.exe',
            'ocr/tessdata/chi_sim.traineddata', 'ocr/tessdata/eng.traineddata')) {
        if (!(Test-Path -LiteralPath (Join-Path $payload $file) -PathType Leaf)) {
            throw "打包文件缺失：$file"
        }
    }

    Write-Host '正在生成 ZIP…'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($payload, $temporaryZip, 'Optimal', $true)
    if ($Installer) {
        Write-Host '正在生成 Windows 安装程序…'
        $csc = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
        if (!(Test-Path -LiteralPath $csc -PathType Leaf)) { throw '找不到 Windows 的 .NET Framework C# 编译器。' }
        $version = (Get-Item -LiteralPath $executable).VersionInfo.ProductVersion
        if ($version -notmatch '^\d+\.\d+\.\d+$') { throw '无法读取截居版本号。' }
        $versionSource = Join-Path $stage 'setup-version.cs'
        Set-Content -LiteralPath $versionSource -Encoding UTF8 -Value @"
[assembly: System.Reflection.AssemblyFileVersion("$version.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("$version")]
"@
        $icon = Join-Path $projectDir 'assets/branding/jieju.ico'
        Invoke-BuildTool $csc @('/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/codepage:65001',
            '/reference:System.IO.Compression.dll', '/reference:System.IO.Compression.FileSystem.dll',
            "/win32icon:$icon", "/out:$temporarySetup", "/resource:$temporaryZip,JiejuPayload",
            (Join-Path $projectDir 'installer/WindowsSetup.cs'), $versionSource)
        if ([IO.File]::Exists($setupPath)) {
            [IO.File]::Replace($temporarySetup, $setupPath, [NullString]::Value)
        } else {
            [IO.File]::Move($temporarySetup, $setupPath)
        }
        Write-Host "已生成 $setupPath"
    }
    # 构建或压缩失败时保留上一次生成的包。
    if ([IO.File]::Exists($archivePath)) {
        [IO.File]::Replace($temporaryZip, $archivePath, [NullString]::Value)
    } else {
        [IO.File]::Move($temporaryZip, $archivePath)
    }
    Write-Host "已生成 $archivePath"
} finally {
    $env:Path = $originalPath
    try {
        if ([IO.File]::Exists($temporaryZip)) {
            Remove-Item -LiteralPath $temporaryZip -Force
        }
        if (Test-Path -LiteralPath $stage -PathType Container) {
            $resolvedStage = (Resolve-Path -LiteralPath $stage).ProviderPath
            $expectedStage = [IO.Path]::GetFullPath((Join-Path $buildDir "stage-$id"))
            if ($resolvedStage -eq $expectedStage) {
                Remove-Item -LiteralPath $resolvedStage -Recurse -Force
            }
        }
    } finally {
        $buildLock.Dispose()
    }
}
