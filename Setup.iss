#ifdef SignedStage
#define Viewer SignedStage + "\RPDF.exe"
#else
#define Viewer "bin\Release\RPDF.exe"
#endif
#define ViewerVersion GetVersionNumbersString(Viewer)
#define Prog "Software\Classes\RPDF.Document"
#define AppKey "Software\Classes\Applications\RPDF.exe"
#define Cap "Software\RyabovDevelopment\RPDF\Capabilities"
[Setup]
AppId=RyabovDevelopment.RPDF
AppName=RPDF Viewer
AppVersion={#ViewerVersion}
AppPublisher=Ryabov Development
AppPublisherURL=https://ryabov.bz/
VersionInfoVersion={#ViewerVersion}
DefaultDirName={localappdata}\Programs\RPDF
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.15063
DisableWelcomePage=yes
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
DisableFinishedPage=yes
ShowLanguageDialog=no
ChangesAssociations=yes
WizardStyle=modern
UninstallDisplayIcon={app}\RPDF.exe
SetupIconFile=icons\RPDF.ico
#ifdef SignedStage
OutputDir={#SignedStage}
SignedUninstallerDir={#SignedStage}
SignTool=rpdf
SignedUninstaller=yes
#else
OutputDir=dist
#endif
OutputBaseFilename=RPDF-Setup-x64
Compression=lzma2
SolidCompression=yes

[Languages]
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "{#Viewer}"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
Type: files; Name: "{userprograms}\RPDF.lnk"; Check: IsUpgrade

[Icons]
Name: "{userprograms}\RPDF Viewer"; Filename: "{app}\RPDF.exe"

[Registry]
Root: HKCU; Subkey: "{#Prog}"; ValueType: string; ValueName: ""; ValueData: "PDF — RPDF Viewer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "{#Prog}\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\RPDF.exe"",-102"
Root: HKCU; Subkey: "{#Prog}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\RPDF.exe"" ""%1"""
Root: HKCU; Subkey: "{#AppKey}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "RPDF Viewer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "{#AppKey}\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\RPDF.exe"",-102"
Root: HKCU; Subkey: "{#AppKey}\SupportedTypes"; ValueType: string; ValueName: ".pdf"; ValueData: ""
Root: HKCU; Subkey: "{#AppKey}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\RPDF.exe"" ""%1"""
Root: HKCU; Subkey: "{#Cap}"; ValueType: string; ValueName: "ApplicationName"; ValueData: "RPDF Viewer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "{#Cap}"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Просмотр и печать PDF"
Root: HKCU; Subkey: "{#Cap}"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\RPDF.exe"",-101"
Root: HKCU; Subkey: "{#Cap}\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "RPDF.Document"
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "RPDF"; ValueData: "{#Cap}"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: string; ValueName: "RPDF.Document"; ValueData: ""; Flags: uninsdeletevalue

[Run]
Filename: "{app}\RPDF.exe"; Flags: nowait skipifsilent

[Code]
function IsUpgrade: Boolean;
begin
  Result := RegKeyExists(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\RyabovDevelopment.RPDF_is1');
end;
