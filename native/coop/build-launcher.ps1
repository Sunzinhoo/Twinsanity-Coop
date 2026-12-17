param([switch]$Check)
$ErrorActionPreference='Stop'
$net="$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$options = @('/nologo','/optimize+','/codepage:65001','/platform:x64',"/lib:$net\WPF",
    '/r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll,System.IO.Compression.dll',
    '/resource:native\coop\UpdateKey.xml,UpdateKey.xml','native\coop\Update.cs','native\coop\LauncherUpdate.cs',
    '/resource:native\coop\Launcher.xaml,Launcher.xaml','/win32icon:native\icon\AppIcon.ico',
    'native\coop\Launcher.cs','native\coop\Pairing.cs','native\coop\HostRoom.cs','native\coop\Island.cs')
if ($Check) {
    & "$net\csc.exe" /define:CHECK_LAUNCHER /target:exe /out:build\LauncherCheck.exe @options native\coop\LauncherCheck.cs
    if ($LASTEXITCODE) { throw 'Falha ao gerar os testes' }
    & .\build\LauncherCheck.exe
    if ($LASTEXITCODE) { throw 'Falha nos testes do launcher' }
}
& "$net\csc.exe" /target:winexe /out:build\Jogar-Coop.exe @options
if ($LASTEXITCODE) { throw 'Falha ao gerar o launcher' }
