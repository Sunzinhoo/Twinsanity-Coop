param([Parameter(Mandatory)][string]$Output,
      [string]$KeyName='Twinsanity-Coop-Sunzinhoo-Updates-1')
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Output){throw 'Informe uma pasta nova'}
if(![Security.Cryptography.CngKey]::Exists($KeyName)){throw 'Chave de assinatura ausente'}
$key=[Security.Cryptography.CngKey]::Open($KeyName)
$rsa=[Security.Cryptography.RSACng]::new($key)
try {
    $expected=(Get-Content -Raw -LiteralPath "$PSScriptRoot\UpdateKey.xml").Trim()
    if($rsa.ToXmlString($false) -cne $expected){throw 'A chave nao confere'}
    $source=Get-Content -Raw -LiteralPath "$PSScriptRoot\Update.cs"
    if($source -notmatch 'const int Current=(\d+);'){throw 'Versao ausente'}
    $version=$Matches[1]
    $strip=(Get-Item build\llvm-mingw-*\bin\llvm-strip.exe).FullName
    & "$PSScriptRoot\build-launcher.ps1" -Check
    $stage=Join-Path $Output 'CoopOnline'
    & "$PSScriptRoot\package.ps1" -Output $stage -Strip $strip
    $zip=Join-Path $Output "Atualizacao-Coop-$version.zip"
    Compress-Archive -LiteralPath "$stage\Jogar-Coop.exe","$stage\CrashTwinsanity.exe","$stage\LEIA-ME.txt" -DestinationPath $zip -CompressionLevel Optimal
    # Existing launchers build the original URL even when skipping versions.
    $packages=@("Atualizacao-Coop-$version.zip")
    if([int]$version -ge 25){
        $packages=@("Update-$version.zip")+$packages
        Copy-Item -LiteralPath $zip -Destination (Join-Path $Output $packages[0])
    }
    $message="Twinsanity-Coop-1|$version|$((Get-Item $zip).Length)|$((Get-FileHash $zip -Algorithm SHA256).Hash)"
    $signature=$rsa.SignData([Text.Encoding]::ASCII.GetBytes($message),[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)
    "$message|$([Convert]::ToBase64String($signature))" | Set-Content -LiteralPath (Join-Path $Output 'coop.txt') -Encoding ascii
    $checks=foreach($name in (@('CoopOnline.zip')+$packages+@('coop.txt'))){
        "$((Get-FileHash (Join-Path $Output $name)).Hash)  $name"
    }
    $checks | Set-Content -LiteralPath (Join-Path $Output 'SHA256SUMS.txt') -Encoding ascii
} finally {
    $rsa.Dispose()
    $key.Dispose()
}
