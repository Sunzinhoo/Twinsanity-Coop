# Run on the signing PC from a trusted checkout of the mod.
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$UpdateHash,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string]$FullHash,
    [switch]$Publish
)
$ErrorActionPreference='Stop'
$repo='Sunzinhoo/Twinsanity-Coop'
$keyName='Twinsanity-Coop-Sunzinhoo-Updates-1'
$source=Get-Content -Raw -LiteralPath "$PSScriptRoot\Update.cs"
if ($source -notmatch 'const int Current=(\d+);'){throw 'Versao ausente'}
$version=[int]$Matches[1]
$tag="v$version"
$small="Atualizacao-Coop-$version.zip"
$full='CoopOnline.zip'
$expected=@{$small=$UpdateHash; $full=$FullHash}
if($version -ge 25){
    $small="Update-$version.zip"
    $expected[$small]=$UpdateHash
}
function Get-VerifiedDraft {
    $json=gh api "repos/$repo/releases?per_page=100"
    if ($LASTEXITCODE){throw 'Falha ao consultar releases'}
    $releases=$json | ConvertFrom-Json
    $draft=@($releases | Where-Object { $_.draft -and $_.tag_name -ceq $tag -and !$_.prerelease })
    if ($draft.Count -ne 1){throw "Rascunho $tag ausente ou duplicado"}
    foreach ($r in $releases) {
        if (!$r.draft -and $r.tag_name -match '^v(\d+)$' -and [int]$Matches[1] -ge $version) {
            throw 'Versao ja publicada ou superada'
        }
    }
    foreach ($asset in $draft[0].assets) {
        if ($asset.name -cnotin (@($expected.Keys)+@('coop.txt','SHA256SUMS.txt'))){throw 'Anexo inesperado'}
    }
    foreach ($name in $expected.Keys) {
        $matchesAsset=@($draft[0].assets | Where-Object { $_.name -ceq $name })
        if ($matchesAsset.Count -ne 1 -or $matchesAsset[0].state -ne 'uploaded' -or
            $matchesAsset[0].digest -ne "sha256:$($expected[$name])"){throw "Anexo divergente: $name"}
    }
    return $draft[0]
}
if (![Security.Cryptography.CngKey]::Exists($keyName)){throw 'Chave de assinatura ausente neste perfil'}
$draft=Get-VerifiedDraft
$stage=Join-Path ([IO.Path]::GetTempPath()) ('CoopRelease-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
foreach ($name in $expected.Keys) {
    $path=Join-Path $stage $name
    gh release download $tag --repo $repo --pattern $name --dir $stage
    if ($LASTEXITCODE -or (Get-FileHash -LiteralPath $path).Hash -ne $expected[$name]){throw "Download invalido: $name"}
}
Expand-Archive -LiteralPath (Join-Path $stage $full) -DestinationPath $stage
$zip=Get-Item -LiteralPath (Join-Path $stage $small)
$message="Twinsanity-Coop-1|$version|$($zip.Length)|$($UpdateHash.ToUpperInvariant())"
$key=[Security.Cryptography.CngKey]::Open($keyName)
try {
    $rsa=[Security.Cryptography.RSACng]::new($key)
    try {
        if ($rsa.ToXmlString($false) -cne (Get-Content -Raw -LiteralPath "$PSScriptRoot\UpdateKey.xml").Trim()){throw 'Chave diferente da oficial'}
        $signature=$rsa.SignData([Text.Encoding]::ASCII.GetBytes($message),[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)
    } finally {$rsa.Dispose()}
} finally {$key.Dispose()}
"$message|$([Convert]::ToBase64String($signature))" | Set-Content -LiteralPath "$stage\coop.txt" -Encoding ascii
$expected['coop.txt']=(Get-FileHash -LiteralPath "$stage\coop.txt").Hash
$checks=foreach ($name in (@($expected.Keys) | Sort-Object)){"$($expected[$name].ToUpperInvariant())  $name"}
$checks | Set-Content -LiteralPath "$stage\SHA256SUMS.txt" -Encoding ascii
$expected['SHA256SUMS.txt']=(Get-FileHash -LiteralPath "$stage\SHA256SUMS.txt").Hash
Push-Location "$PSScriptRoot\..\.."
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & "$PSScriptRoot\check-update.ps1" -Output $stage
} finally {Pop-Location}
Write-Host "Assinatura e instalacao verificadas em $stage"
if (!$Publish){return}
foreach ($name in 'coop.txt','SHA256SUMS.txt') {
    gh release upload $tag "$stage\$name" --repo $repo --clobber
    if ($LASTEXITCODE){throw "Falha no envio de $name"}
}
$confirmed=Get-VerifiedDraft
if ($confirmed.id -ne $draft.id -or $confirmed.target_commitish -ne $draft.target_commitish){throw 'Rascunho alterado'}
gh release edit $tag --repo $repo --draft=false --latest
if ($LASTEXITCODE){throw 'Falha na publicacao'}
& "$PSScriptRoot\..\..\build\UpdateCheck.exe" --online $version
if ($LASTEXITCODE){throw 'Confira o manifesto no canal publicado'}
