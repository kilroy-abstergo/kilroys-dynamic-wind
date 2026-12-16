# Isolated file rehearsal. No game, live folders or manager processes.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Kits,[Parameter(Mandatory)][string]$Releases)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$fixture=Join-Path $root ('build\layout-'+[guid]::NewGuid().ToString('N'))
$inspect=Join-Path $root 'tools\Inspect-Wind.ps1'
$zips=Get-ChildItem -LiteralPath $Kits -File -Filter '*.zip'
$archives=@($zips|Where-Object Name -match '-DMM-Core(-Build-\d+)?\.zip$')
$readers=@($zips|Where-Object Name -match '-(Reader-Manual|DMM-Reader-Build-\d+)\.zip$')
if($archives.Count -ne 1 -or $readers.Count -ne 1){throw 'Need one set of kits'}
Expand-Archive -LiteralPath $archives[0].FullName -DestinationPath "$fixture\mods"
Expand-Archive -LiteralPath $readers[0].FullName -DestinationPath "$fixture\addon"
$core="$fixture\mods\KilroyDynamicWind\KilroyDynamicWind.asi"
$reader="$fixture\addon\bin64\BSX\plugins\KilroyWindWeather.dll"
$version=(Get-Item -LiteralPath $core).VersionInfo.ProductVersion
if($version -notmatch '\(build (\d+)\)$'){throw 'Core lacks its build version'}
$build=[int]$Matches[1]
if($build -ge 20 -and (Get-Item -LiteralPath $reader).VersionInfo.ProductVersion -ne $version){
    throw 'Reader and core version resources must agree from build 020'
}
function Assert-LayoutCheck($report,$key,$expected){
    $entries=@($report|Where-Object Check -eq $key)
    if($entries.Count -ne 1 -or $entries[0].Result -ne $expected -or !$entries[0].Details){
        throw "Expected a single $expected for $key. Received $($entries.Result -join ', ')"
    }
}
function Assert-CleanLayout($report){
    $bad=@($report|Where-Object Result -in 'Missing','Review','Conflict')
    if($bad.Count){throw "Unexpected diagnostics for $($bad.Check -join ', ')"}
}
foreach($v in 1,2){
    $base="$fixture\pair$v\bin64"
    [void][IO.Directory]::CreateDirectory("$base\BSX\plugins")
    [void][IO.Directory]::CreateDirectory("$base\CDAL")
    Copy-Item -LiteralPath "$Releases\runtime9$v\cdal.dll" -Destination $base
    Copy-Item -LiteralPath "$Releases\runtime9$v\CDAL\cdal-1.0.0.4014.cdal" -Destination "$base\CDAL"
    $ini=Join-Path $base 'KilroyDynamicWind.ini'
    [IO.File]::WriteAllText($ini,"[Wind]"+[Environment]::NewLine+"Multiplier=0.05")
    $pin=(Get-FileHash -LiteralPath $ini).Hash
    foreach($pass in 1,2){
        Copy-Item -LiteralPath $core -Destination $base -Force
        $report=@(& $inspect -Bin64 $base -ExpectedBuild $build -GameVersion '1.0.0.4014')
        Assert-CleanLayout $report
        Assert-LayoutCheck $report 'Core' 'Present'
    }
    # Manual needs none of these. Only request the Adaptive prerequisites explicitly.
    $report=@(& $inspect -Bin64 $base -Adaptive -ExpectedBuild ($build+1) -GameVersion '1.0.0.9999')
    Assert-LayoutCheck $report 'Core build' 'Review'
    foreach($key in 'Database','BSX.asi','BSX\plugins\BSX.Lua.dll','BSX\plugins\KilroyWindWeather.dll'){
        Assert-LayoutCheck $report $key 'Missing'
    }
    $plugins="$base\BSX\plugins"
    Copy-Item -LiteralPath $reader,"$Releases\bsx9$v\BSX\plugins\BSX.Lua.dll" -Destination $plugins
    Copy-Item -LiteralPath "$Releases\bsx9$v\BSX\bsx.ini" -Destination "$base\BSX"
    foreach($bsx in $v,(3-$v),$v){
        Copy-Item -LiteralPath "$Releases\bsx9$bsx\BSX.asi" -Destination $base -Force
        $report=@(& $inspect -Bin64 $base -Adaptive)
        $expected=if($v -eq $bsx){'Present'}else{'Review'}
        Assert-LayoutCheck $report 'Runtime pair' $expected
        if($v -eq $bsx){Assert-CleanLayout $report}
        if(@($report|Where-Object Result -in 'Missing','Conflict').Count){throw 'Reader staging mismatch'}
    }
    # The BSX.Lua DLLs have no file versions. Unknown copies warrant a question only.
    Copy-Item -LiteralPath "$Releases\bsx9$(3-$v)\BSX\plugins\BSX.Lua.dll" -Destination $plugins -Force
    Assert-LayoutCheck @(& $inspect -Bin64 $base) 'BSX.Lua pair' 'Review'
    [IO.File]::WriteAllText("$plugins\BSX.Lua.dll",'unidentified copy')
    $report=@(& $inspect -Bin64 $base)
    Assert-LayoutCheck $report 'BSX.Lua pair' 'Verify'
    Assert-CleanLayout $report
    Copy-Item -LiteralPath "$Releases\bsx9$v\BSX\plugins\BSX.Lua.dll" -Destination $plugins -Force
    [IO.File]::WriteAllLines("$base\BSX\bsx.ini",@('[BSX]',';SafeMode=1','WorldReady=1','[Other]','WorldReady=0'))
    [IO.File]::WriteAllLines("$plugins\BSX.Lua.dll.ini",@('[Lua]','SnapshotProvider=1','[Other]','SnapshotProvider=0'))
    Assert-CleanLayout @(& $inspect -Bin64 $base)
    [IO.File]::WriteAllLines("$base\BSX\bsx.ini",@('[BSX]','SafeMode=1','WorldReady = 0 ; disabled'))
    [IO.File]::WriteAllLines("$plugins\BSX.Lua.dll.ini",@('[Lua]','snapshotprovider = 0'))
    $report=@(& $inspect -Bin64 $base)
    foreach($key in 'WorldReady','SafeMode','SnapshotProvider'){Assert-LayoutCheck $report $key 'Review'}
    if((Get-FileHash -LiteralPath $ini).Hash -ne $pin){throw 'INI changed'}
    if((Get-FileHash -LiteralPath "$base\KilroyDynamicWind.asi").Hash -ne (Get-FileHash -LiteralPath $core).Hash){throw 'Core mismatch'}
    "PASS CDAL 0.9.$v, BSX and BSX.Lua 0.7.$v, stale core, database, Adaptive dependencies, mixed files, settings and retained 5% profile."
}

# Simulate a manager retaining the old filename next to a renamed byte-for-byte copy.
Copy-Item -LiteralPath $core -Destination "$base\alias.asi"
Copy-Item -LiteralPath $reader -Destination "$plugins\alias.dll"
Copy-Item -LiteralPath $reader -Destination "$plugins\KilroyWindWeather.dll.disabled"
$backup=[IO.Directory]::CreateDirectory("$base\Backups").FullName
Copy-Item -LiteralPath $reader,$core -Destination $backup
$report=@(& $inspect -Bin64 $base)
Assert-LayoutCheck $report 'Core' 'Conflict'
Assert-LayoutCheck $report 'Reader name' 'Review'
if($report.Check -contains 'Nested reader' -or $report.Check -contains 'Nested core'){throw 'Backups misclassified'}
if(($report|Where-Object Check -eq 'Reader name').Details -notlike '*alias.dll*'){throw 'Renamed reader missed'}
Copy-Item -LiteralPath "$base\BSX.asi" -Destination "$plugins\KilroyWindWeather.dll" -Force
Assert-LayoutCheck @(& $inspect -Bin64 $base) 'Reader build' 'Review'
if($build -ge 20){
    [IO.File]::WriteAllText("$plugins\KilroyWindWeather.dll",'unstamped reader')
    Assert-LayoutCheck @(& $inspect -Bin64 $base) 'Reader build' 'Review'
}
"PASS renamed duplicates, ignored backups, mismatched reader and core build $build."

# Older named backups are common after manager updates. Exercise the metadata
# path with a disposable copy of each kit and a distinct file length. Never load it.
$base="$fixture\versioned\bin64"
$plugins="$base\BSX\plugins"
[void][IO.Directory]::CreateDirectory($plugins)
[void][IO.Directory]::CreateDirectory("$base\CDAL")
Copy-Item -LiteralPath $core,"$Releases\bsx92\BSX.asi" -Destination $base
Copy-Item -LiteralPath $reader,"$Releases\bsx91\BSX\plugins\BSX.Lua.dll" -Destination $plugins
Copy-Item -LiteralPath $core -Destination "$base\previous.asi"
Copy-Item -LiteralPath $reader -Destination "$plugins\previous.dll"
Copy-Item -LiteralPath "$Releases\bsx91\BSX.asi" -Destination "$base\loader.asi"
foreach($aliasPath in "$base\previous.asi","$plugins\previous.dll"){
    [IO.File]::AppendAllText($aliasPath,'fixture')
}
$bsxCfg="$base\BSX\bsx.ini"
$luaCfg="$plugins\BSX.Lua.dll.ini"
[IO.File]::WriteAllLines($bsxCfg,@('[BSX]','SafeMode=0','[BSX]','SafeMode=0','WorldReady=two'))
[IO.File]::WriteAllLines($luaCfg,@('[Lua]','SnapshotProvider=1 ; literal'))
$report=@(& $inspect -Bin64 $base -Adaptive)
Assert-LayoutCheck $report 'CDAL' 'Missing'
Assert-LayoutCheck $report 'Core' 'Conflict'
if($build -ge 20){Assert-LayoutCheck $report 'Reader name' 'Review'}
foreach($key in 'BSX name','BSX.Lua pair','WorldReady','SafeMode','SnapshotProvider'){Assert-LayoutCheck $report $key 'Review'}
foreach($name in "$base\previous.asi","$plugins\previous.dll","$base\loader.asi"){
    [IO.File]::Move($name,"$name.disabled")
}
Copy-Item -LiteralPath "$Releases\runtime92\cdal.dll" -Destination $base
$db="$base\CDAL\cdal-1.0.0.4014.cdal"
[IO.File]::WriteAllBytes($db,[byte[]]@())
[IO.File]::WriteAllBytes("$plugins\BSX.Lua.dll",[byte[]]@())
[IO.File]::WriteAllText($luaCfg,'#'*65537)
$report=@(& $inspect -Bin64 $base -GameVersion '1.0.0.4014')
foreach($key in 'Database','BSX.Lua pair','SnapshotProvider'){Assert-LayoutCheck $report $key 'Review'}
Copy-Item -LiteralPath "$Releases\runtime92\CDAL\cdal-1.0.0.4014.cdal" -Destination $db -Force
Copy-Item -LiteralPath "$Releases\bsx92\BSX\plugins\BSX.Lua.dll" -Destination $plugins -Force
[IO.File]::WriteAllLines($bsxCfg,@('[BSX]','SafeMode=0#valid','WorldReady=1 ; enabled'))
[IO.File]::WriteAllLines($luaCfg,@('[Lua]',';SnapshotProvider=0','SnapshotProvider=1'))
$locked=[IO.File]::Open($luaCfg,'Open','Read','None')
try{Assert-LayoutCheck @(& $inspect -Bin64 $base) 'SnapshotProvider' 'Verify'}finally{$locked.Dispose()}
$locked=[IO.File]::Open("$plugins\BSX.Lua.dll",'Open','Read','None')
try{Assert-LayoutCheck @(& $inspect -Bin64 $base) 'BSX.Lua pair' 'Verify'}finally{$locked.Dispose()}
Assert-CleanLayout @(& $inspect -Bin64 $base -GameVersion '1.0.0.4014')
[IO.File]::Move("$base\BSX.asi","$base\BSX\BSX.asi")
[IO.File]::Move("$plugins\BSX.Lua.dll","$base\BSX.Lua.dll")
$report=@(& $inspect -Bin64 $base)
foreach($key in 'BSX path','BSX.Lua path'){Assert-LayoutCheck $report $key 'Review'}
foreach($key in 'BSX.asi','BSX\plugins\BSX.Lua.dll'){Assert-LayoutCheck $report $key 'Missing'}
"PASS renamed different bytes, mixed host without CDAL, empty and locked files, invalid switches, disabled aliases, misplaced dependencies."
