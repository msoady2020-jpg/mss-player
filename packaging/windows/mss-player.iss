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

; One identity for the app and the installer: the same three ProgIDs and the
; same 47 extensions the player actually decodes. HKA is HKCU for a per-user
; install and HKLM for an all-users one; the app itself always writes HKCU.
[Registry]
Root: HKA; Subkey: "Software\Classes\mss.player.video"; ValueType: string; ValueName: ""; ValueData: "MSS Player video"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\mss.player.video\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"",0"
Root: HKA; Subkey: "Software\Classes\mss.player.video\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\mss.player.audio"; ValueType: string; ValueName: ""; ValueData: "MSS Player audio"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\mss.player.audio\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"",0"
Root: HKA; Subkey: "Software\Classes\mss.player.audio\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\mss.player.subtitle"; ValueType: string; ValueName: ""; ValueData: "MSS Player subtitle"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\mss.player.subtitle\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"",0"
Root: HKA; Subkey: "Software\Classes\mss.player.subtitle\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""

Root: HKA; Subkey: "Software\Classes\.3gp\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.asf\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.avi\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.dat\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.divx\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.f4v\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.flv\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.iso\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m2ts\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m2v\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m4v\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mkv\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mov\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mp4\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mpeg\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mpg\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mts\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mxf\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ogv\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.rm\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.rmvb\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ts\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.vob\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.webm\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.wmv\OpenWithProgids"; ValueType: none; ValueName: "mss.player.video"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.aac\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.aif\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.aiff\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.alac\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ape\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.dff\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.dsf\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mka\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.oga\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.opus\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.wma\OpenWithProgids"; ValueType: none; ValueName: "mss.player.audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.srt\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.vtt\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ass\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.ssa\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.sub\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.sbv\OpenWithProgids"; ValueType: none; ValueName: "mss.player.subtitle"; ValueData: ""; Flags: uninsdeletevalue

Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "MSS Player"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"",0"
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mss-player.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".3gp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".asf"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".avi"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".dat"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".divx"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".f4v"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".flv"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".iso"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".m2ts"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".m2v"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".m4v"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mkv"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mov"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mp4"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mpeg"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mpg"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mts"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mxf"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ogv"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".rm"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".rmvb"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ts"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".vob"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".webm"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".wmv"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".aac"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".aif"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".aiff"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".alac"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ape"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".dff"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".dsf"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".flac"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".m4a"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mka"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".mp3"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".oga"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ogg"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".opus"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".wav"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".wma"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".srt"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".vtt"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ass"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".ssa"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".sub"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\mss-player.exe\SupportedTypes"; ValueType: none; ValueName: ".sbv"; ValueData: ""; Flags: uninsdeletevalue

Root: HKA; Subkey: "Software\mss.player\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "MSS Player"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\mss.player\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Offline media player"
Root: HKA; Subkey: "Software\mss.player\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\mss-player.exe"",0"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".3gp"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".asf"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".avi"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".dat"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".divx"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".f4v"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flv"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".iso"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m2ts"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m2v"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4v"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mkv"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mov"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp4"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mpeg"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mpg"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mts"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mxf"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ogv"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".rm"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".rmvb"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ts"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".vob"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".webm"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wmv"; ValueData: "mss.player.video"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aac"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aif"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aiff"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".alac"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ape"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".dff"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".dsf"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flac"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4a"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mka"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp3"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".oga"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ogg"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".opus"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wav"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wma"; ValueData: "mss.player.audio"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".srt"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".vtt"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ass"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ssa"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".sub"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\mss.player\Capabilities\FileAssociations"; ValueType: string; ValueName: ".sbv"; ValueData: "mss.player.subtitle"
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "MSS Player"; ValueData: "Software\mss.player\Capabilities"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\mss-player.exe"; Description: "{cm:LaunchProgram,MSS Player}"; Flags: nowait postinstall skipifsilent
