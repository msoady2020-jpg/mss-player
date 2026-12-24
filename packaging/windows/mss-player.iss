; MSS Player - Inno Setup 6 script
; Build: ISCC.exe /DAppVersion=2.1.0 /DSourceDir=dist\portable /DOutputDir=dist packaging\windows\mss-player.iss
#ifndef AppVersion
  #define AppVersion "2.1.0"
#endif
#ifndef SourceDir
  #define SourceDir "dist\portable"
#endif
#ifndef OutputDir
  #define OutputDir "dist"
#endif

[Setup]
AppId={{7C1E5B4A-2E36-4B7A-9C1D-4F0B2E8A6D31}
AppName=MSS Player
AppVersion={#AppVersion}
AppPublisher=MSS
DefaultDirName={autopf}\MSS Player
DefaultGroupName=MSS Player
DisableProgramGroupPage=yes
OutputDir={#OutputDir}
OutputBaseFilename=MSS-Player-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\mss-player.exe
; The installer and the Add/Remove Programs entry use the same icon the exe
; carries, so there is one artwork file and no second, stale copy.
SetupIconFile=mss-player.ico
PrivilegesRequiredOverridesAllowed=dialog

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "associate"; Description: "Associate video and audio files with MSS Player"; GroupDescription: "File associations:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\MSS Player"; Filename: "{app}\mss-player.exe"
Name: "{group}\Uninstall MSS Player"; Filename: "{uninstallexe}"
Name: "{autodesktop}\MSS Player"; Filename: "{app}\mss-player.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Video"; ValueType: string; ValueName: ""; ValueData: "MSS Player video file"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Video\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\mss-player.exe,0"
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Video\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Audio"; ValueType: string; ValueName: ""; ValueData: "MSS Player audio file"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Audio\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\mss-player.exe,0"
Root: HKA; Subkey: "Software\Classes\MSSPlayer.Audio\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\.mkv\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mp4\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.avi\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mov\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.webm\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m4v\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ts\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mts\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Video"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Audio"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Audio"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Audio"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Audio"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: string; ValueName: "MSSPlayer.Audio"; ValueData: ""; Tasks: associate; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\SystemFileAssociations\.mkv\shell\AddToMSSPlayer"; ValueType: string; ValueName: ""; ValueData: "Add to MSS Player library"; Tasks: associate

[Run]
Filename: "{app}\mss-player.exe"; Description: "{cm:LaunchProgram,MSS Player}"; Flags: nowait postinstall skipifsilent
