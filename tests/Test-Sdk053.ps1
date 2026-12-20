[CmdletBinding()]
param([Parameter(Mandatory)][string]$Official,[Parameter(Mandatory)][string]$PreviousSdk,
      [Parameter(Mandatory)][string]$Python)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$build=Join-Path $root 'build'
$reader=Join-Path $build 'KilroyWindWeather.dll'
$core=Join-Path $build 'KilroyDynamicWind.asi'
$versionHeader=Get-Content -LiteralPath "$root\src\version.h" -Raw
if($versionHeader -notmatch '(?m)^#define KILROY_BUILD ([0-9]+)\s*$'){throw 'Missing build number'}
$expected=[int]$Matches[1]
$test=Join-Path $build ('compatibility-'+[guid]::NewGuid().ToString('N'))
$bin=Join-Path $test 'bin64'
$plugins=Join-Path $bin 'BSX\plugins'
New-Item -Path $plugins -ItemType Directory |Out-Null
New-Item -Path (Join-Path $bin 'CDAL') -ItemType Directory |Out-Null
$runtime=Join-Path $Official 'runtime'
$addons=Join-Path $Official 'bsx'
$database=Get-ChildItem -Path "$runtime\CDAL\cdal-1*.cdal" -File
if($database.Count -ne 3){throw 'Expected all 3 unmodified CDAL 0.10.0 game databases'}
& $Python -B (Join-Path $PSScriptRoot 'database_053.py') $database.FullName
if($LASTEXITCODE){throw 'Wind data check failed'}
foreach($db in $database){Copy-Item -LiteralPath $db.FullName -Destination (Join-Path $bin 'CDAL')}
foreach($name in 'cdal.dll'){Copy-Item -LiteralPath (Join-Path $runtime $name) -Destination $bin}
Copy-Item -LiteralPath "$addons\BSX.asi" -Destination $bin
Copy-Item -LiteralPath "$addons\BSX\bsx.ini" -Destination (Join-Path $bin 'BSX')
Copy-Item -LiteralPath "$addons\BSX\plugins\BSX.Lua.dll",$reader -Destination $plugins
Copy-Item -LiteralPath $core -Destination $bin
function Confirm-SdkPair([string]$cdal,[string]$bsx,[string]$lua,[string]$runtimeVersion,[string]$bsxVersion){
    & "$build\runtime-probe.exe" $cdal $runtimeVersion
    if($LASTEXITCODE){throw "CDAL runtime failure $runtimeVersion"}
    & "$build\sdk-pairs.exe" $cdal $bsx $lua $reader $runtimeVersion $bsxVersion
    if($LASTEXITCODE){throw "BSX runtime failure $bsxVersion"}
}
Confirm-SdkPair "$bin\cdal.dll" "$bin\BSX.asi" "$plugins\BSX.Lua.dll" '0.10.0' '0.8.0'
Confirm-SdkPair "$PreviousSdk\lib\cdal.dll" "$PreviousSdk\bsx\bin\BSX.asi" "$PreviousSdk\bsx\bin\BSX.Lua.dll" '0.9.2' '0.7.2'
function Read-FixtureLayout {
    & "$root\tools\Inspect-Wind.ps1" -Bin64 $bin -Adaptive -ExpectedBuild $expected -GameVersion 1.0.0.4090
}
$clean=@(Read-FixtureLayout)
$clean | ForEach-Object {"$($_.Check) $($_.Result) $($_.Details)"}
if($clean | Where-Object Result -in 'Conflict','Review','Missing'){throw 'Unexpected setup issue'}
if(!($clean | Where-Object {$_.Check -eq 'Runtime pair' -and $_.Result -eq 'Present'})){throw 'Host version not recognized'}
if($clean | Where-Object {$_.Check -eq 'BSX.Lua pair' -and $_.Result -eq 'Verify'}){throw 'Lua version not recognized'}
Copy-Item -LiteralPath "$PreviousSdk\bsx\bin\BSX.Lua.dll" -Destination $plugins -Force
if(!(Read-FixtureLayout | Where-Object {$_.Check -eq 'BSX.Lua pair' -and $_.Result -eq 'Review'})){throw 'Wrong Lua accepted'}
Copy-Item -LiteralPath "$PreviousSdk\bsx\bin\BSX.asi" -Destination $bin -Force
if(!(Read-FixtureLayout | Where-Object {$_.Check -eq 'Runtime pair' -and $_.Result -eq 'Review'})){throw 'Wrong host accepted'}
Write-Output 'PASS current layout, mixed Lua detected and mixed host detected.'
