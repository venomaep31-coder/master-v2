[Setup]
AppId={{8F3B6C21-5D7A-4E0B-9C4F-2A1D7E9B5C10}
AppName=CurveClip EQ
AppVersion=0.1.0
AppPublisher=CurveClip
DefaultDirName={autopf}\CurveClip EQ
DisableProgramGroupPage=yes
OutputDir=Output
OutputBaseFilename=CurveClipEQ-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin

[Types]
Name: "full"; Description: "VST3 + Standalone"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom
Name: "app"; Description: "Standalone app"; Types: full custom

[Files]
Source: "..\build\CurveClipEQ_artefacts\Release\VST3\CurveClip EQ.vst3\*"; DestDir: "{commoncf64}\VST3\CurveClip EQ.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\CurveClipEQ_artefacts\Release\Standalone\CurveClip EQ.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\CurveClip EQ"; Filename: "{app}\CurveClip EQ.exe"; Components: app
