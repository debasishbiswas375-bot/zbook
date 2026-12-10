; Inno Setup script: packs dist\ZBooks (program + Qt + SQLCipher DLLs) into ONE offline installer.
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

[Setup]
AppId={{E72BD2A2-930E-4FFB-8512-2FDECE8AE792}
AppName=ZBooks
AppVersion={#AppVersion}
AppPublisher=ZBooks
DefaultDirName={autopf}\ZBooks
DefaultGroupName=ZBooks
OutputDir=..\dist
OutputBaseFilename=ZBooks-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
WizardStyle=modern
SetupIconFile=..\resources\zbooks.ico
UninstallDisplayIcon={app}\zbooks.exe

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "..\dist\ZBooks\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\ZBooks"; Filename: "{app}\zbooks.exe"
Name: "{autodesktop}\ZBooks"; Filename: "{app}\zbooks.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\zbooks.exe"; Description: "Start ZBooks"; Flags: nowait postinstall skipifsilent

; Company data lives in folders the user chooses, never inside the install folder,
; so uninstalling does not touch any accounts.
