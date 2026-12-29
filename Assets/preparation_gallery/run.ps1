$galleryRepo = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$galleryExecutable = Join-Path $galleryRepo 'build/debug-vs/bin/VulkanApp.exe'
if (-not (Test-Path -LiteralPath $galleryExecutable)) {
    throw 'Build the debug-vs preset before opening the preparation gallery.'
}
# Present the gallery in the standalone runtime.
Start-Process -FilePath $galleryExecutable -ArgumentList '--preparation-gallery' `
    -WorkingDirectory (Split-Path -Parent $galleryExecutable)
