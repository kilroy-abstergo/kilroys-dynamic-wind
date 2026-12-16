[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Archive,[string]$WizardSchema)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$project=Split-Path $PSScriptRoot
$core='bin64/KilroyDynamicWind.asi'
$reader='bin64/BSX/plugins/KilroyWindWeather.dll'
$expected=@{
    $core='build/KilroyDynamicWind.asi'
    $reader='build/KilroyWindWeather.dll'
    'Examples/KilroyDynamicWind.ini'='KilroyDynamicWind.ini'
    'fomod/ModuleConfig.xml'='fomod/ModuleConfig.xml'
    'fomod/info.xml'='fomod/info.xml.in'
}
foreach($name in @('README.md','RELEASE-NOTES.md','KNOWN_ISSUES.md','LICENSE','licenses/CDAL-LICENSE.txt','licenses/CDAL-THIRD-PARTY-NOTICES.md','licenses/CMM-LICENSE.txt')){
    $expected[$name]=$name
}
$zipPath=(Resolve-Path -LiteralPath $Archive).Path
$zip=[IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $names=@($zip.Entries | ForEach-Object {$_.FullName.Replace('\','/')})
    if(Compare-Object ($expected.Keys | Sort-Object) ($names | Sort-Object) -CaseSensitive){
        throw 'The archive has missing, duplicate or unexpected entries.'
    }
    foreach($entry in $zip.Entries){
        $name=$entry.FullName.Replace('\','/')
        $stream=$entry.Open()
        if($name -ceq 'fomod/info.xml'){
            $textReader=[IO.StreamReader]::new($stream)
            try {$info=$textReader.ReadToEnd()} finally {$textReader.Dispose()}
            $meta=(Get-Item -LiteralPath (Join-Path $project $expected[$core])).VersionInfo.ProductVersion
            $version=$meta.Split(' ')[0]
            $template=[IO.File]::ReadAllText((Join-Path $project $expected[$name]))
            if($template.Replace('__KILROY_VERSION__',$version) -cne $info -or ([xml]$info).fomod.Version -cne $version){
                throw 'Wizard metadata does not match the runtime.'
            }
            continue
        }
        try {$hash=(Get-FileHash -InputStream $stream).Hash} finally {$stream.Dispose()}
        if($hash -ne (Get-FileHash -LiteralPath (Join-Path $project $expected[$name])).Hash){
            throw "Packaged content differs from its source: $name"
        }
    }
} finally {$zip.Dispose()}

$tempRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$fixture=Join-Path $tempRoot ('KilroyCopyTest-'+[Guid]::NewGuid().ToString('N'))
$kit=Join-Path $fixture 'package'
$game=Join-Path $fixture 'game'
try {
    [IO.Directory]::CreateDirectory($game) | Out-Null
    [IO.Compression.ZipFile]::ExtractToDirectory($zipPath,$kit)
    $wizardPath=Join-Path $kit 'fomod/ModuleConfig.xml'
    if($WizardSchema){
        $settings=[System.Xml.XmlReaderSettings]::new()
        $settings.DtdProcessing='Prohibit'
        $settings.XmlResolver=$null
        $settings.Schemas.XmlResolver=$null
        $null=$settings.Schemas.Add([string]::Empty,(Resolve-Path -LiteralPath $WizardSchema).Path)
        $settings.ValidationType='Schema'
        $validator=[System.Xml.XmlReader]::Create($wizardPath,$settings)
        try {while($validator.Read()){} } finally {$validator.Dispose()}
        Write-Output 'Archived wizard passed the supplied FOMOD XSD.'
    }
    [xml]$wizard=Get-Content -Raw -LiteralPath $wizardPath
    $groups=@($wizard.SelectNodes('/config/installSteps/installStep/optionalFileGroups/group'))
    if($groups.Count -ne 1 -or $groups[0].type -cne 'SelectExactlyOne'){
        throw 'Expected one exclusive choice between Core and Adaptive.'
    }
    $variants=@{'Core only'=@($core); 'Core and Adaptive weather'=@($core,$reader)}
    $options=@($groups[0].SelectNodes('plugins/plugin'))
    if(Compare-Object ($variants.Keys | Sort-Object) ($options.name | Sort-Object) -CaseSensitive){
        throw 'Wizard choices differ from the documented install modes.'
    }
    foreach($option in $options){
        if(!$option.SelectSingleNode('files')){throw "Missing file list for $($option.name)."}
        $files=@($wizard.SelectNodes('/config/requiredInstallFiles/file'))+@($option.SelectNodes('files/file'))
        $destinations=@($files | ForEach-Object {$_.destination.Replace('\','/')})
        if(Compare-Object ($variants[$option.name] | Sort-Object) ($destinations | Sort-Object) -CaseSensitive){
            throw "Unexpected install destinations for $($option.name)."
        }
        $root=Join-Path $fixture $option.name
        $bin=[IO.Directory]::CreateDirectory((Join-Path $root 'bin64')).FullName
        $userFile=Join-Path $bin 'KilroyDynamicWind.ini'
        [IO.File]::WriteAllLines($userFile,@('[Wind]','Multiplier=0.35','[Hotkeys]','Increase=Alt+F8'))
        $preserved=(Get-FileHash -LiteralPath $userFile).Hash
        foreach($pass in 1,2){
            foreach($file in $files){
                $relative=$file.destination.Replace('\','/')
                if($file.source.Replace('\','/') -cne $relative){throw 'Unexpected wizard source path.'}
                $dest=Join-Path $root $relative
                [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
                Copy-Item -LiteralPath (Join-Path $kit $relative) -Destination $dest -Force
                if((Get-FileHash -LiteralPath $dest).Hash -ne (Get-FileHash -LiteralPath (Join-Path $project $expected[$relative])).Hash){
                    throw "Wrong $relative for $($option.name)."
                }
            }
        }
        if((Get-FileHash -LiteralPath $userFile).Hash -ne $preserved){throw 'The wizard changed existing player settings.'}
        if($option.name -ceq 'Core only' -and (Test-Path -LiteralPath (Join-Path $root $reader))){throw 'Core-only install included the optional reader.'}
    }
    $fresh=Join-Path $fixture 'fresh'
    [IO.Directory]::CreateDirectory($fresh) | Out-Null
    Copy-Item -LiteralPath (Join-Path $kit 'bin64') -Destination $fresh -Recurse
    if(!(Test-Path -LiteralPath (Join-Path $fresh $core)) -or
       !(Test-Path -LiteralPath (Join-Path $fresh $reader)) -or
       (Test-Path -LiteralPath (Join-Path $fresh 'bin64/KilroyDynamicWind.ini'))){
        throw 'Fresh installation layout failed.'
    }
    $plugins=Join-Path $game 'bin64/BSX/plugins'
    [IO.Directory]::CreateDirectory($plugins) | Out-Null
    $ini=Join-Path $game 'bin64/KilroyDynamicWind.ini'
    $shared=Join-Path $plugins 'existing-player-file.ini'
    [IO.File]::WriteAllLines($ini,@('[Wind]','Multiplier=0.35','[Hotkeys]','Increase=Alt+F8','Panel=Home'))
    [IO.File]::WriteAllText($shared,'Player-owned BSX settings')
    $iniHash=(Get-FileHash -LiteralPath $ini).Hash
    $sharedHash=(Get-FileHash -LiteralPath $shared).Hash
    [IO.File]::WriteAllText((Join-Path $game $core),'Earlier core fixture')
    [IO.File]::WriteAllText((Join-Path $game $reader),'Earlier reader fixture')
    $backup=[IO.Directory]::CreateDirectory((Join-Path $fixture 'backup')).FullName
    foreach($path in @($core,$reader)){Copy-Item -LiteralPath (Join-Path $game $path) -Destination $backup}
    foreach($pass in 1,2){
        Copy-Item -LiteralPath (Join-Path $kit 'bin64') -Destination $game -Recurse -Force
        foreach($path in @($core,$reader)){
            if((Get-FileHash -LiteralPath (Join-Path $game $path)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $kit $path)).Hash){
                throw "Update pass $pass failed for $path"
            }
        }
    }
    foreach($path in @($core,$reader)){
        $original=Join-Path $backup ([IO.Path]::GetFileName($path))
        $installed=Join-Path $game $path
        Copy-Item -LiteralPath $original -Destination $installed -Force
        if((Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath $original).Hash){throw "Rollback failed for $path"}
    }
    if((Get-FileHash -LiteralPath $ini).Hash -ne $iniHash -or (Get-FileHash -LiteralPath $shared).Hash -ne $sharedHash){
        throw 'Player settings or shared files changed.'
    }
    Write-Output 'Player ZIP verified: exact contents, fresh install, two upgrade passes, preserved settings and rollback.'
} finally {
    $resolved=[IO.Path]::GetFullPath($fixture)
    if([IO.Path]::GetDirectoryName($resolved) -eq $tempRoot.TrimEnd('\') -and [IO.Path]::GetFileName($resolved) -match '^KilroyCopyTest-[a-f0-9]{32}$' -and [IO.Directory]::Exists($resolved)){
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
