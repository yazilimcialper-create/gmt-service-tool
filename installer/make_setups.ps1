# GMT - Qt Installer Framework ile üç derleme için ayrı offline setup üretir.
# Kullanım: powershell -ExecutionPolicy Bypass -File installer\make_setups.ps1
$ErrorActionPreference = 'Stop'
$Root    = Split-Path -Parent $PSScriptRoot
$Version = '0.3.1'
$Today   = Get-Date -Format 'yyyy-MM-dd'
$Ifw     = (Get-ChildItem 'C:\Qt\Tools\QtInstallerFramework\*\bin\binarycreator.exe' | Sort-Object FullName | Select-Object -Last 1).FullName
if (-not $Ifw) { throw 'binarycreator.exe bulunamadı (Qt Installer Framework)' }
$OutDir  = Join-Path $Root 'setups'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)

$VcCrt = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT' -Directory |
         Sort-Object FullName | Select-Object -Last 1

$kits = @(
    @{ Id='MinGW';      Build='build';      Compiler='MinGW-w64 GCC 13.1.0'; Symbols=@('gmt.debug','gmt.map');      Qt='C:\Qt\6.8.3\mingw_64';
       Runtime=@('C:\Qt\Tools\mingw1310_64\bin\libgcc_s_seh-1.dll','C:\Qt\Tools\mingw1310_64\bin\libstdc++-6.dll','C:\Qt\Tools\mingw1310_64\bin\libwinpthread-1.dll');
       Deploy=@('--release') },
    @{ Id='MSVC';       Build='build-msvc'; Compiler='MSVC 19.44 (Visual Studio 2022)'; Symbols=@('gmt.pdb','gmt.map'); Qt='C:\Qt\6.8.3\msvc2022_64';
       Runtime=@("$($VcCrt.FullName)\msvcp140.dll","$($VcCrt.FullName)\msvcp140_1.dll","$($VcCrt.FullName)\msvcp140_2.dll","$($VcCrt.FullName)\vcruntime140.dll","$($VcCrt.FullName)\vcruntime140_1.dll");
       Deploy=@('--release') },
    @{ Id='LLVM-MinGW'; Build='build-llvm'; Compiler='LLVM-MinGW Clang 17.0.6'; Symbols=@('gmt.pdb','gmt.map'); Qt='C:\Qt\6.8.3\llvm-mingw_64';
       Runtime=@('C:\Qt\Tools\llvm-mingw1706_64\x86_64-w64-mingw32\bin\libc++.dll','C:\Qt\Tools\llvm-mingw1706_64\x86_64-w64-mingw32\bin\libunwind.dll');
       Deploy=@() }   # llvm-mingw eklentileri --release ile tanınmıyor; otomatik algılama kullanılır
)

foreach ($k in $kits) {
    $id   = $k.Id
    $base = Join-Path $PSScriptRoot $id
    $pkg  = Join-Path $base 'packages\com.gmt.servicetool'
    $data = Join-Path $pkg 'data'
    $meta = Join-Path $pkg 'meta'
    $cfg  = Join-Path $base 'config'
    if (Test-Path $base) { Remove-Item -Recurse -Force $base }
    New-Item -ItemType Directory -Force $data, $meta, $cfg | Out-Null

    # 1) Temiz dağıtım: yalnızca gmt.exe + windeployqt çıktısı + derleyici çalışma zamanı
    Copy-Item -LiteralPath (Join-Path $Root "$($k.Build)\gmt.exe") $data
    $wd = Join-Path $k.Qt 'bin\windeployqt.exe'
    $args = $k.Deploy + @('--no-translations', '--no-compiler-runtime', (Join-Path $data 'gmt.exe'))
    & $wd @args | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "windeployqt başarısız: $id" }
    foreach ($r in $k.Runtime) { Copy-Item -LiteralPath $r $data -Force }
    # windeployqt'nin bıraktığı gereksiz yükleyici dosyası varsa sil
    Get-ChildItem $data -Filter 'vc_redist*.exe' -ErrorAction SilentlyContinue | Remove-Item -Force

    # 2) IFW yapılandırması
    $config = @"
<?xml version="1.0" encoding="UTF-8"?>
<Installer>
    <Name>GMT Ground Maintenance Tool ($id)</Name>
    <Version>$Version</Version>
    <Title>GMT Ground Maintenance Tool $Version ($id)</Title>
    <Publisher>GMT</Publisher>
    <StartMenuDir>GMT ($id)</StartMenuDir>
    <TargetDir>@HomeDir@/AppData/Local/Programs/GMT/$id</TargetDir>
    <MaintenanceToolName>GMTMaintenanceTool</MaintenanceToolName>
    <WizardStyle>Modern</WizardStyle>
    <AllowNonAsciiCharacters>true</AllowNonAsciiCharacters>
</Installer>
"@
    [IO.File]::WriteAllText((Join-Path $cfg 'config.xml'), $config, $utf8)

    $package = @"
<?xml version="1.0" encoding="UTF-8"?>
<Package>
    <DisplayName>GMT Ground Maintenance Tool ($id)</DisplayName>
    <Description>CAN/CCP servis aracı, dahili sanal ECU ile. Derleyici: $id, Qt 6.8.3.</Description>
    <Version>$Version</Version>
    <ReleaseDate>$Today</ReleaseDate>
    <Default>true</Default>
    <ForcedInstallation>true</ForcedInstallation>
    <RequiresAdminRights>false</RequiresAdminRights>
    <Script>installscript.qs</Script>
</Package>
"@
    [IO.File]::WriteAllText((Join-Path $meta 'package.xml'), $package, $utf8)

    $script = @"
function Component() {}

Component.prototype.createOperations = function()
{
    component.createOperations();
    if (systemInfo.productType === "windows") {
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT ($id).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool ($id)");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT ($id) - sanal ECU ile otomatik.lnk", "--auto",
            "workingDirectory=@TargetDir@", "description=GMT - sanal ECU'ya otomatik bağlan");
        component.addOperation("CreateShortcut", "@TargetDir@/GMTMaintenanceTool.exe",
            "@StartMenuDir@/GMT ($id) kaldır.lnk", "workingDirectory=@TargetDir@");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@DesktopDir@/GMT ($id).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool ($id)");
    }
}
"@
    [IO.File]::WriteAllText((Join-Path $meta 'installscript.qs'), $script, $utf8)

    # 3) Offline setup
    $out = Join-Path $OutDir "GMT-$Version-$id-setup.exe"
    if (Test-Path $out) { Remove-Item -Force $out }
    & $Ifw --offline-only -c (Join-Path $cfg 'config.xml') -p (Join-Path $base 'packages') $out
    if ($LASTEXITCODE -ne 0) { throw "binarycreator başarısız: $id" }
    "{0}  {1:N1} MB" -f $out, ((Get-Item $out).Length / 1MB)

    # 4) Sembol paketi (setup'ın içine girmez): PDB/.debug + MAP + BENIOKU.txt
    $exe  = Join-Path $data 'gmt.exe'
    $sha  = (Get-FileHash -Algorithm SHA256 $exe).Hash
    $stage = Join-Path $base 'symbols'
    New-Item -ItemType Directory -Force $stage | Out-Null
    foreach ($s in $k.Symbols) { Copy-Item -LiteralPath (Join-Path $Root "$($k.Build)\$s") $stage }
    $how = if ($id -eq 'MinGW') { 'gmt.debug: DWARF sembolleri (gdb). gmt.exe ile aynı klasöre koyun; gdb .gnu_debuglink ile otomatik bulur.' }
           else { 'gmt.pdb: CodeView sembolleri (Visual Studio / WinDbg). gmt.exe ile aynı klasöre ya da sembol yoluna koyun.' }
    $readme = @"
GMT $Version - $id hata ayıklama sembolleri
Derleyici : $($k.Compiler), Qt 6.8.3, Release
gmt.exe SHA256 : $sha
(Bu semboller yalnızca bu SHA256'ya sahip gmt.exe ile eşleşir: GMT-$Version-$id-setup.exe içindeki exe.)

$how
gmt.map: bağlayıcı MAP dosyası; adres -> fonksiyon/nesne eşlemesi (çökme adresini çözmek için).
"@
    [IO.File]::WriteAllText((Join-Path $stage 'BENIOKU.txt'), $readme, (New-Object System.Text.UTF8Encoding($true)))
    $zip = Join-Path $OutDir "GMT-$Version-$id-symbols.zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
    "{0}  {1:N1} MB  exe SHA256 {2}" -f $zip, ((Get-Item $zip).Length / 1MB), $sha
}
