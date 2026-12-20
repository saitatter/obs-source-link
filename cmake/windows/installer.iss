; SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef AppName
  #define AppName "OBS Source Link"
#endif
#ifndef AppId
  #define AppId "obs-source-link"
#endif
#ifndef AppVersion
  #define AppVersion "0.2.0"
#endif
#ifndef AppPublisher
  #define AppPublisher "OBS Source Link contributors"
#endif
#ifndef AppURL
  #define AppURL "https://github.com/saitatter/obs-source-link"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\release\RelWithDebInfo\obs-source-link"
#endif
#ifndef LicenseFile
  #define LicenseFile "..\..\LICENSE"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\release"
#endif
#ifndef OutputBaseFilename
  #define OutputBaseFilename "obs-source-link-0.2.0-windows-x64-Installer"
#endif

[Setup]
AppId={{8E9B4C21-5F7A-4D89-B21C-3E4A7D90F1B2}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
DefaultDirName={commonappdata}\obs-studio\plugins\{#AppId}
DisableProgramGroupPage=yes
LicenseFile={#LicenseFile}
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseFilename}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
CloseApplications=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: dirifempty; Name: "{app}\bin\64bit"
Type: dirifempty; Name: "{app}\bin"
Type: dirifempty; Name: "{app}\data\effects"
Type: dirifempty; Name: "{app}\data\locale"
Type: dirifempty; Name: "{app}\data"
Type: dirifempty; Name: "{app}"
