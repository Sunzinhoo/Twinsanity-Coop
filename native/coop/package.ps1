# Run from the repository, after the Windows build. Never includes an ISO or player files.
param([string]$Output = "build\package\CoopOnline",[string]$Strip)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path "build\native\cmake").Path
if (Test-Path -LiteralPath $Output) { throw "Escolha uma pasta nova para o pacote: $Output" }
$dest = (New-Item -ItemType Directory -Path $Output).FullName
$null = New-Item -ItemType Directory -Path "$dest\User", "$dest\Logs", "$dest\licenses"
foreach ($file in 'CrashTwinsanity.exe','avcodec-63.dll','avutil-61.dll','swresample-7.dll','SDL3.dll') {
    Copy-Item -LiteralPath "$source\$file" -Destination $dest
}
if ($Strip) {
    & $Strip -o "$dest\CrashTwinsanity.exe" "$source\CrashTwinsanity.exe"
    if ($LASTEXITCODE) { throw 'Falha ao retirar dados de depuracao' }
}
Copy-Item -LiteralPath "$source\fonts" -Destination $dest -Recurse
Copy-Item -LiteralPath "build\Jogar-Coop.exe", "$PSScriptRoot\LEIA-ME.txt" -Destination $dest
Copy-Item -LiteralPath 'LICENSE','THIRD_PARTY_NOTICES.md' -Destination "$dest\licenses"
Copy-Item -Path 'build\native\deps\ffmpeg-*\LICENSE.txt' -Destination "$dest\licenses\FFmpeg-LICENSE.txt"
if (Test-Path '..\licenses') {
    Copy-Item -Path '..\licenses\*.txt','..\licenses\*.md' -Destination "$dest\licenses"
}
'Coop Online - manter o modo portatil para isolar os saves.' | Set-Content -LiteralPath "$dest\portable.txt" -Encoding ascii
$zip = "$dest.zip"
if (Test-Path -LiteralPath $zip) { throw "O arquivo ja existe: $zip" }
Compress-Archive -LiteralPath $dest -DestinationPath $zip -CompressionLevel Fastest
Get-FileHash -LiteralPath $zip
