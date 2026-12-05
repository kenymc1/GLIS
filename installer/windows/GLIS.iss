; Inno Setup script for GLIS (Windows 10/11, 64-bit).
; Build: iscc /DMyVersion=0.4.0 /DBuildDir=C:\path\to\build installer\windows\GLIS.iss

#ifndef MyVersion
  #define MyVersion "0.4.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\GLIS_artefacts\Release"

[Setup]
AppId={{8DABE113-5F38-4E28-B780-001E9A3DAA2B}
AppName=GLIS
AppVersion={#MyVersion}
AppPublisher=McEastlandAudio
DefaultDirName={autopf}\McEastlandAudio\GLIS
DefaultGroupName=GLIS
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#BuildDir}\installer
OutputBaseFilename=GLIS-{#MyVersion}-windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=GLIS
SetupIconFile=..\..\Resources\icon\GLIS.ico
UninstallDisplayIcon={app}\GLIS.exe

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose what to install"; Flags: iscustom

[Components]
Name: "vst3"; Description: "GLIS VST3 effect (for Ableton Live and most DAWs)"; Types: full custom; Flags: fixed
Name: "app";  Description: "GLIS standalone app"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Put an GLIS icon on the desktop"; Components: app

[Files]
; VST3 bundles go in the shared VST3 folder every DAW scans: C:\Program Files\Common Files\VST3
Source: "{#Art}\VST3\GLIS.vst3\*"; DestDir: "{commoncf64}\VST3\GLIS.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\Standalone\GLIS.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\GLIS"; Filename: "{app}\GLIS.exe"; Components: app
Name: "{autodesktop}\GLIS"; Filename: "{app}\GLIS.exe"; Components: app; Tasks: desktopicon
Name: "{group}\Uninstall GLIS"; Filename: "{uninstallexe}"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\GLIS.vst3"
