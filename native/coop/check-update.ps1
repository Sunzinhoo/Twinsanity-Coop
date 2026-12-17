param([Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
$net="$env:windir\Microsoft.NET\Framework64\v4.0.30319"
function Build-UpdateCheck([string]$source,[string]$output) {
& "$net\csc.exe" /nologo /codepage:65001 /target:exe /define:CHECK_UPDATES /platform:x64 "/lib:$net\WPF" /r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll,System.IO.Compression.dll /resource:native\coop\UpdateKey.xml,UpdateKey.xml "/out:$output" $source native\coop\UpdateCheck.cs
if ($LASTEXITCODE) {throw 'check build'}
}
Build-UpdateCheck "native\coop\Update.cs" "build\UpdateCheck.exe"
.\build\UpdateCheck.exe $Output
if($LASTEXITCODE){throw 'Falha no teste de atualizacao'}
