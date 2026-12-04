param(
    [Parameter(Mandatory=$true)][string]$ArchivePath,
    [string]$PluginRoot=(Split-Path -Parent $PSScriptRoot),
    [switch]$Extract
)
$ErrorActionPreference='Stop'
$catalog=Get-Content -LiteralPath (Join-Path (Split-Path -Parent $PSScriptRoot) 'asset-bundles.json') -Raw | ConvertFrom-Json
$archive=(Resolve-Path -LiteralPath $ArchivePath).Path
$bundle=@($catalog.bundles | Where-Object {$_.file -ceq [IO.Path]::GetFileName($archive)})
if($bundle.Count -ne 1){throw 'Archive filename is not in this version asset catalog.'}
$bundle=$bundle[0]
if((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -cne $bundle.sha256){throw 'Archive SHA256 mismatch.'}
$root=[IO.Path]::GetFullPath($PluginRoot)
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip=[IO.Compression.ZipFile]::OpenRead($archive)
try {
    $seen=@{};$entries=@{}
    foreach($entry in $zip.Entries){
        $name=$entry.FullName.Replace('\','/')
        if([IO.Path]::IsPathRooted($name) -or $name.Contains(':') -or ($name.Split('/') -contains '..') -or (($entry.ExternalAttributes -shr 16) -band 61440) -eq 40960){throw 'Unsafe archive path or symbolic link.'}
        $path=[IO.Path]::GetFullPath((Join-Path $root $name))
        if(-not $path.StartsWith($root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Archive path escaped the plugin directory.'}
        if($seen.ContainsKey($path)){throw 'Duplicate archive destination.'}
        $seen[$path]=$true
        if($name.EndsWith('/')){continue}
        $entries[$name]=$entry
    }
    if(-not $entries.ContainsKey($bundle.manifest)){throw 'Missing bundle manifest.'}
    $reader=[IO.StreamReader]::new($entries[$bundle.manifest].Open())
    try{$manifest=$reader.ReadToEnd() | ConvertFrom-Json}finally{$reader.Dispose()}
    if($manifest.version -cne $catalog.version -or $manifest.kind -cne $bundle.kind -or $entries.Count -ne @($manifest.files).Count+1){throw 'Bundle contents do not match the catalog.'}
    $plans=@()
    foreach($file in $manifest.files){
        if(-not $entries.ContainsKey($file.path)){throw 'Manifest member is missing.'}
        $entry=$entries[$file.path]
        $stream=$entry.Open();$hasher=[Security.Cryptography.SHA256]::Create()
        try{$hash=[BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-','').ToLowerInvariant()}finally{$hasher.Dispose();$stream.Dispose()}
        if($hash -cne $file.sha256 -or $entry.Length -ne $file.bytes){throw 'Archive member verification failed.'}
        $dest=[IO.Path]::GetFullPath((Join-Path $root $file.path))
        # Existing directory junctions/symlinks could otherwise escape the root.
        $ancestor=$dest
        while($ancestor -and $ancestor.Length -ge $root.Length){
            if(Test-Path -LiteralPath $ancestor){
                if((Get-Item -LiteralPath $ancestor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Refusing extraction through a symlink or junction.'}
            }
            $ancestor=[IO.Path]::GetDirectoryName($ancestor)
        }
        $exists=Test-Path -LiteralPath $dest
        if($exists -and (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash.ToLowerInvariant() -cne $hash){throw "Existing file differs; nothing overwritten: $dest"}
        $plans+=@{entry=$entry;destination=$dest;exists=$exists;sha256=$hash}
    }
    if($Extract){
        foreach($plan in $plans){
            if($plan.exists){continue}
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($plan.destination)) | Out-Null
            $entryStream=$plan.entry.Open();$destinationStream=[IO.File]::Open($plan.destination,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
            try{$entryStream.CopyTo($destinationStream)}finally{$destinationStream.Dispose();$entryStream.Dispose()}
            if((Get-FileHash -LiteralPath $plan.destination -Algorithm SHA256).Hash.ToLowerInvariant() -cne $plan.sha256){throw 'Extracted file verification failed.'}
        }
    }
    [pscustomobject]@{bundle=$bundle.file;version=$catalog.version;files=$plans.Count;extracted=[bool]$Extract;destination=$root} | ConvertTo-Json
} finally {$zip.Dispose()}
