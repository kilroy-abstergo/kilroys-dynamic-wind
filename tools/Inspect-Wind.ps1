# Read-only inventory for a static bin64. No modules are loaded and no profile is read.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Bin64,
    [switch]$Adaptive,
    [ValidatePattern('^\d+\.\d+\.\d+\.\d+$')][string]$GameVersion,
    [ValidateRange(1,2147483647)][int]$ExpectedBuild
)
$ErrorActionPreference='Stop'
function Write-WindCheck($key,$level,$note){[pscustomobject]@{Check=$key;Result=$level;Details=$note}}
function Test-WindLink($item){
    # Synced local files can have a reparse flag with no link target.
    ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -and ($item.LinkType -or $item.LinkTarget -or $item.Target)
}
$folder=Get-Item -LiteralPath $Bin64 -Force
if(!$folder.PSIsContainer -or $folder.PSProvider.Name -ne 'FileSystem'){throw 'Supply a bin64 directory.'}
for($dir=$folder;$dir;$dir=$dir.Parent){
    if(Test-WindLink $dir){throw 'Supply a local bin64 path without symbolic links or junctions.'}
}

# All later checks use this one inventory. Direct lookups must not follow a
# skipped BSX or CDAL junction, a linked file, or a disabled directory.
$files=@{}
$links=@{}
function Get-WindInventory([string]$Directory,[string]$Prefix,[int]$Depth){
    foreach($item in Get-ChildItem -LiteralPath $Directory -Force){
        $relative=$Prefix+$item.Name
        if(Test-WindLink $item){
            $links[$relative]=$true
            Write-WindCheck 'Skipped link' 'Verify' "$relative was skipped. Check its contents separately."
            continue
        }
        if($item.PSIsContainer){
            if($Depth -lt 3 -and $item.Name -notmatch '(^|[. _-])(disabled|backups?|bak|off)($|[. _-])'){
                Get-WindInventory $item.FullName ($relative+'\') ($Depth+1)
            }
        }elseif($item.Extension -in '.asi','.dll','.cdal','.ini' -or $relative -eq 'BSX\loading-plugin.txt'){
            $files[$relative]=$item
        }
    }
}
Get-WindInventory $folder.FullName '' 0
function Test-WindEntry([string]$file){$files.ContainsKey($file)}
function Write-WindMissing($file,$key,$note){
    # A linked dependency needs manual verification. Its absence is unknown.
    $part=''
    foreach($name in $file.Split('\')){
        $part+=$name
        if($links.ContainsKey($part)){return}
        $part+='\'
    }
    Write-WindCheck $key 'Missing' $note
}
$hashes=@{}
function Get-WindDigest($item){
    if(!$hashes.ContainsKey($item.FullName)){
        try{$hashes[$item.FullName]=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256 -ErrorAction Stop).Hash}
        catch{$hashes[$item.FullName]=''}
    }
    [string]$hashes[$item.FullName]
}
function Get-WindVersion($item){
    try{$item.VersionInfo}catch{return $null}
}
function Test-WindCopy($item,$original){
    # Only compare accessible files. Two failed digest reads do not establish identity.
    $original -and $item.Length -gt 0 -and $item.Length -eq $original.Length -and
        (Get-WindDigest $item) -and (Get-WindDigest $item) -eq (Get-WindDigest $original)
}
$core='KilroyDynamicWind.asi'
$reader='BSX\plugins\KilroyWindWeather.dll'
$lua='BSX\plugins\BSX.Lua.dll'
$coreFix='Use one owner. In DMM enable or update the core under ASI Mods, then check F10.'
$readerFix='Merge the matching reader bin64 into the game root. Keep only BSX\plugins\KilroyWindWeather.dll.'
$otherCores=@()
foreach($path in ($files.Keys | Sort-Object)){
    $item=$files[$path]
    if($path -eq $core -or $path -eq $reader){continue}
    if($item.Name -eq 'BSX.Lua.dll' -and $path -ne $lua){
        Write-WindCheck 'BSX.Lua path' 'Review' "Found $path outside BSX\plugins. Keep the matching BSX.Lua.dll in BSX\plugins."
    }
    if($item.Name -eq 'BSX.asi' -and $path -ne 'BSX.asi'){
        Write-WindCheck 'BSX path' 'Review' "Found $path outside the root. Keep the matching BSX.asi in bin64."
    }
    # A manager can leave a differently named, older binary with different
    # bytes. Only look at metadata in loader locations. No module is loaded.
    $info=$null
    if(($item.Extension -eq '.asi' -and $path -notlike '*\*') -or
       ($item.Extension -eq '.dll' -and $item.DirectoryName -eq (Join-Path $folder.FullName 'BSX\plugins'))){
        $info=Get-WindVersion $item
    }
    $wind=$info.ProductName -eq "Kilroy's Dynamic Wind"
    if($path -ne 'BSX.asi' -and $info.OriginalFilename -eq 'BSX.asi' -and $info.ProductName -eq 'BSX'){
        Write-WindCheck 'BSX name' 'Review' "Check renamed BSX host $path ($($info.ProductVersion)). Keep one BSX.asi in bin64."
    }
    if($item.Extension -eq '.asi' -and (($wind -and $info.OriginalFilename -eq $core) -or $item.Name -like '*Kilroy*Wind*.asi' -or (Test-WindCopy $item $files[$core]))){
        if($path -like '*\*'){Write-WindCheck 'Nested core' 'Review' "$path is outside the bin64 root. $coreFix"}
        else{$otherCores+=$path}
    }elseif($item.Extension -eq '.dll' -and (($wind -and $info.OriginalFilename -eq 'KilroyWindWeather.dll') -or $item.Name -like '*Kilroy*Wind*Weather*.dll' -or (Test-WindCopy $item $files[$reader]))){
        if($path -eq 'KilroyWindWeather.dll'){Write-WindCheck 'Reader path' 'Conflict' "Reader was flattened. $readerFix"}
        elseif($item.DirectoryName -eq (Join-Path $folder.FullName 'BSX\plugins')){
            Write-WindCheck 'Reader name' 'Review' "Check a possible renamed or duplicate reader at $path. $readerFix"
        }else{Write-WindCheck 'Nested reader' 'Review' "$path is outside BSX\plugins. $readerFix"}
    }
}
$coreVersion=$null
$coreBuild=0
if(!(Test-WindEntry $core)){
    Write-WindMissing $core 'Core' "Expected $core directly in bin64. $coreFix"
    if($otherCores.Count){Write-WindCheck 'Core name' 'Review' ("Check renamed files before adding a core. Found "+($otherCores -join ', '))}
}else{
    $coreInfo=Get-WindVersion $files[$core]
    $coreVersion=$coreInfo.ProductVersion
    if($coreVersion -match '\(build (\d+)\)$'){[void][int]::TryParse($Matches[1],[ref]$coreBuild)}
    if($otherCores.Count){Write-WindCheck 'Core' 'Conflict' ("Additional wind ASI candidates in bin64 include "+($otherCores -join ', ')+". $coreFix")}
    elseif(!$coreBuild -or $coreInfo.OriginalFilename -ne $core){Write-WindCheck 'Core' 'Review' "Unexpected core metadata. Verify the official ZIP. $coreFix"}
    else{Write-WindCheck 'Core' 'Present' $coreVersion}
    if($ExpectedBuild -and $coreBuild -ne $ExpectedBuild){
        Write-WindCheck 'Core build' 'Review' "Expected build $($ExpectedBuild.ToString('D3')). Found '$coreVersion'. $coreFix"
    }
}
$pair=@{'0.9.1'='0.7.1';'0.9.2'='0.7.2';'0.10.0'='0.8.0'}
$expectedBsx=$null
if(Test-WindEntry 'cdal.dll'){
    $cdalInfo=Get-WindVersion $files['cdal.dll']
    $v=$cdalInfo.ProductVersion
    if($v -and $pair.ContainsKey($v) -and $cdalInfo.OriginalFilename -eq "cdal.dll"){
        $expectedBsx=$pair[$v]
        Write-WindCheck 'CDAL' 'Verify' "File version $v. Runtime must confirm API 10+, required exports and a matching database."
    }else{Write-WindCheck 'CDAL' 'Review' "Unverified CDAL metadata (version '$v'). Check API 10+, required exports and the game database in the runtime report."}
    if($GameVersion -and (Test-WindEntry "CDAL\cdal-$GameVersion.cdal") -and !$files["CDAL\cdal-$GameVersion.cdal"].Length){
        Write-WindCheck 'Database' 'Review' "The database for $GameVersion is empty. Restore it from the matching CDAL archive."
    }elseif($GameVersion -and !(Test-WindEntry "CDAL\cdal-$GameVersion.cdal")){
        Write-WindMissing "CDAL\cdal-$GameVersion.cdal" 'Database' "Close the game and run CDAL\Update CDAL.cmd. Verify CDAL\cdal-$GameVersion.cdal for game $GameVersion."
    }elseif(!($files.Keys -match '^CDAL\\cdal-\d+\.\d+\.\d+\.\d+\.cdal$')){
        if(!($links.Keys -match '^CDAL\\cdal-.*\.cdal$')){
            Write-WindMissing 'CDAL' 'Database' 'Install the CDAL database for your exact game version under bin64\CDAL.'
        }
    }else{Write-WindCheck 'Database' 'Verify' 'Database file found. Check the actual game version and database match in the report.'}
}else{Write-WindMissing 'cdal.dll' 'CDAL' 'Install CDAL (API 10+) with its matching game database in bin64.'}
$loader=@('winmm.dll','version.dll','winhttp.dll','wininet.dll' | Where-Object {Test-WindEntry $_})
$found=if($loader.Count){$loader -join ', '}else{'none of the common names'}
Write-WindCheck 'Loader' 'Verify' "Confirm one working x64 ASI loader and Visual C++ x64 runtime. Found $found."
if(Test-WindEntry 'CalmerDynamicWind.asi'){Write-WindCheck 'Wind owner' 'Conflict' 'Use only one direct wind modifier.'}
foreach($name in @('CrimsonWeather.asi','PywelWeather.asi','SeasonsOfPywel.asi','Trinity.asi')){
    if(Test-WindEntry $name){Write-WindCheck $name 'Review' 'Check its wind controls. Avoid simultaneous weather writers.'}
}
if(Test-WindEntry 'CrimsonModMenu.asi'){Write-WindCheck 'CMM' 'Present' 'Optional. Check F5 and key conflicts with other menus.'}

function Test-WindSwitch($path,$section,$key,$expected){
    if(!(Test-WindEntry $path)){return}
    if($files[$path].Length -gt 65536){
        Write-WindCheck $key 'Review' "$path exceeds 64 KiB. Check $key and the BSX log."
        return
    }
    $active=$false
    try{
        $values=@(foreach($line in [IO.File]::ReadLines($files[$path].FullName)){
            $line=$line.Trim()
            if($line -match '^[;#]'){continue}
            # Core BSX strips inline comments. Lua plugin values retain them.
            if($section -eq 'BSX'){$line=($line -replace '[;#].*$','').Trim()}
            if($line -match '^\[(.*)\]$'){$active=$Matches[1].Trim() -eq $section}
            elseif($active -and $line -match "^$key\s*=(.*)$"){$Matches[1].Trim()}
        })
    }catch{
        Write-WindCheck $key 'Verify' "Cannot read $path. Check [$section] $key=$expected after closing the editor."
        return
    }
    # Missing keys use defaults. Avoid assuming which duplicate is active.
    if($values.Count -gt 1 -or ($values.Count -eq 1 -and $values[0] -ne [string]$expected)){
        Write-WindCheck $key 'Review' "Check [$section] $key=$expected in $path for Adaptive. Use one entry and a numeric value."
    }
}
if(Test-WindEntry 'SimpleCinematicTravel.asi'){
    Write-WindCheck 'Travel' 'Verify' 'Check the travel build for this patch. Compare the same route with wind shortcuts enabled and disabled. File presence alone does not imply a conflict.'
}
if($Adaptive -or (Test-WindEntry $reader)){
    if(Test-WindEntry 'BSX\loading-plugin.txt'){
        Write-WindCheck 'BSX startup' 'Review' 'A marker may be temporary. Check BSX\bsx.log for SafeMode after startup. Repair the listed plugin first. Do not clear the marker while the game runs.'
    }
    foreach($file in 'BSX.asi',$lua,$reader){
        if(Test-WindEntry $file){Write-WindCheck $file 'Present' 'File detected only.'}
        elseif($file -eq $reader){Write-WindMissing $file $file $readerFix}
        else{Write-WindMissing $file $file "Restore $file from the BSX release paired with CDAL. Manual works without Adaptive."}
    }
    $bsx=$null
    if(Test-WindEntry 'BSX.asi'){
        $hostInfo=Get-WindVersion $files['BSX.asi']
        $bsx=$hostInfo.ProductVersion
        if($hostInfo.OriginalFilename -ne 'BSX.asi' -or $bsx -notin $pair.Values){
            Write-WindCheck 'Runtime pair' 'Review' "Unexpected BSX metadata (version '$bsx'). Check the paired archive."
            $bsx=$null
        }elseif(!$expectedBsx){
            Write-WindCheck 'Runtime pair' 'Verify' "Found BSX $bsx. Check CDAL before using Adaptive."
        }elseif($bsx -ne $expectedBsx){Write-WindCheck 'Runtime pair' 'Review' "CDAL $v expects BSX $expectedBsx. Found '$bsx'. Use matching BSX and BSX.Lua."}
        else{Write-WindCheck 'Runtime pair' 'Present' "CDAL $v and BSX $bsx."}
    }
    # A missing or unknown CDAL does not hide a mismatch within BSX.
    $targetLua=if($expectedBsx){$expectedBsx}else{$bsx}
    if($targetLua -and (Test-WindEntry $lua)){
        # BSX.Lua lacks a version resource. Only identify verified release copies.
        $luaVersions=@{
            'F3EB21791BBED063939AE2CBF918BAE6BFC5D8F7FDF10A8BA1D33E810D080A95'='0.7.1'
            '053DD324D00109E51A2A6906D862D0B63DF0F0BCBCDE9EE80C79B440735FBBC6'='0.7.2'
            '1A4EE161FE31DB3FE6A563B996C4FB20025796909D03A963528DD4722416FCC8'='0.8.0'
        }
        $luaVersion=$luaVersions[(Get-WindDigest $files[$lua])]
        if(!$files[$lua].Length){Write-WindCheck 'BSX.Lua pair' 'Review' 'BSX.Lua.dll is empty. Restore it from the matching BSX archive.'}
        elseif(!$luaVersion){Write-WindCheck 'BSX.Lua pair' 'Verify' "Unrecognized or unreadable file. Verify BSX.Lua came from the BSX $targetLua archive."}
        elseif($luaVersion -ne $targetLua){Write-WindCheck 'BSX.Lua pair' 'Review' "File matches BSX $luaVersion. Restore the matched set from the BSX $targetLua archive."}
    }
    if(Test-WindEntry $reader){
        $readerInfo=Get-WindVersion $files[$reader]
        $readerVersion=$readerInfo.ProductVersion
        if($readerVersion -and $coreVersion -and $coreVersion -ne $readerVersion){
            Write-WindCheck 'Reader build' 'Review' "Core $coreVersion and reader $readerVersion differ. $readerFix"
        }elseif($readerVersion -and $readerInfo.OriginalFilename -ne 'KilroyWindWeather.dll'){
            Write-WindCheck 'Reader build' 'Review' "Unexpected reader metadata. $readerFix"
        }elseif(!$readerVersion){
            $level=if($coreBuild -ge 20){'Review'}else{'Verify'}
            Write-WindCheck 'Reader build' $level "Reader has no version stamp. Check for an older reader. $readerFix"
        }
    }
    Test-WindSwitch 'BSX\bsx.ini' 'BSX' 'WorldReady' 1
    Test-WindSwitch 'BSX\bsx.ini' 'BSX' 'SafeMode' 0
    Test-WindSwitch 'BSX\plugins\BSX.Lua.dll.ini' 'Lua' 'SnapshotProvider' 1
}
if(Test-WindEntry 'KilroyDynamicWind.ini'){Write-WindCheck 'Settings' 'Keep' 'Back up this INI outside the game before updating. DMM Delete can remove it.'}
