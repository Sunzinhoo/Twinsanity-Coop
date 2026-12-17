param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Destination){throw 'Escolha um destino novo'}
git clone --no-checkout https://github.com/GioPixelGH/Crash-Twinsanity-Windows.git $Destination
if($LASTEXITCODE){throw 'Falha no clone'}
git -C $Destination -c core.autocrlf=false checkout --detach e9f1a8aca7938058f42fd521500de45fa57011fd
if($LASTEXITCODE){throw 'Falha ao selecionar a base'}
git -C $Destination -c core.autocrlf=false apply "$PSScriptRoot\coop.patch"
if($LASTEXITCODE){throw 'Falha ao aplicar o patch'}
Copy-Item -LiteralPath "$PSScriptRoot\native\coop" -Destination "$Destination\native" -Recurse
foreach($file in 'coop.cpp','coop.h','coop_link.h'){
    Copy-Item -LiteralPath "$PSScriptRoot\src\platform\native\$file" -Destination "$Destination\src\platform\native"
}
Write-Host "Pronto. Consulte $Destination\native\coop\README.md"
