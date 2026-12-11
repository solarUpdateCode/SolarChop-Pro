[Setup]
AppName=SolarChop
AppVersion=1.0.0
AppPublisher=PixyDreams Audio
DefaultDirName={autopf}\PixyDreams Audio\SolarChop
DefaultGroupName=SolarChop
OutputBaseFilename=SolarChop-Setup-1.0.0-Win64
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Components]
Name: "vst3"; Description: "SolarChop VST3 Plugin (64-bit)"; Types: full compact custom; Flags: fixed
Name: "standalone"; Description: "SolarChop Standalone App"; Types: full

[Files]
Source: "..\..\build\SolarChop_artefacts\Release\VST3\SolarChop.vst3\*"; DestDir: "{commoncf64}\VST3\SolarChop.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\build\SolarChop_artefacts\Release\Standalone\SolarChop.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{group}\SolarChop"; Filename: "{app}\SolarChop.exe"; Components: standalone
