; Stu-Stu-Studio - Windows installer (Inno Setup 6). Built by the GitHub Actions workflow:
;   ISCC /DAppVersion=1.0.0 /DDistDir=<folder with the packaged files> /DOutDir=<output folder> packaging\installer.iss
; Installs the VST3 into C:\Program Files\Common Files\VST3 (where every DAW looks), the
; stand-alone app, StuSim and the guide into Program Files\Stu-Stu-Studio, plus an uninstaller.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef DistDir
  #define DistDir "..\dist"
#endif
#ifndef OutDir
  #define OutDir "..\installer-out"
#endif

#define AppName      "Stu-Stu-Studio"
#define AppPublisher "Stu-Stu-Studio, designed by R.J."
#define AppUrl       "https://github.com/rohanjoshi529/stu-stu-studio"

[Setup]
; Never change AppId: Windows uses it to recognise updates and the uninstaller.
AppId={{6C1E5A2B-8F3D-4E57-9B0A-5D7C2E91F4A3}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
AppUpdatesURL={#AppUrl}/releases
AppCopyright=Copyright (C) 2026 R.J. - free software under the GNU AGPL v3
VersionInfoVersion={#AppVersion}
VersionInfoCompany={#AppPublisher}
VersionInfoProductName={#AppName}
VersionInfoDescription={#AppName} installer - 3D mix visualizer, designed by R.J.
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile={#DistDir}\LICENSE.txt
InfoAfterFile={#DistDir}\README-INSTALL.txt
OutputDir={#OutDir}
OutputBaseFilename=Stu-Stu-Studio-{#AppVersion}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName={#AppName} {#AppVersion}
UninstallDisplayIcon={app}\Stu-Stu-Studio.exe
CloseApplications=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Components]
Name: "vst3";       Description: "VST3 plug-in (C:\Program Files\Common Files\VST3)"; Types: full compact custom; Flags: fixed
Name: "standalone"; Description: "Stand-alone app and StuSim (try it without a DAW)"; Types: full

[Files]
; The plug-in: the whole Stu-Stu-Studio.vst3 bundle folder into the shared VST3 folder.
Source: "{#DistDir}\Stu-Stu-Studio.vst3\*"; DestDir: "{commoncf64}\VST3\Stu-Stu-Studio.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#DistDir}\Standalone\Stu-Stu-Studio.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#DistDir}\StuSim\StuSim.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#DistDir}\How-to-mix-with-Stu-Stu-Studio.html"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\README-INSTALL.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\CREDITS.txt"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
; An older copy of the bundle may contain files the new one doesn't: start clean.
Type: filesandordirs; Name: "{commoncf64}\VST3\Stu-Stu-Studio.vst3"

[Icons]
Name: "{group}\How to mix with Stu-Stu-Studio"; Filename: "{app}\How-to-mix-with-Stu-Stu-Studio.html"
Name: "{group}\Stu-Stu-Studio (stand-alone)"; Filename: "{app}\Stu-Stu-Studio.exe"; Components: standalone
Name: "{group}\StuSim (24 pretend tracks)"; Filename: "{app}\StuSim.exe"; Components: standalone
Name: "{group}\Uninstall Stu-Stu-Studio"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\How-to-mix-with-Stu-Stu-Studio.html"; Description: "Open the guide ""How to mix with Stu-Stu-Studio"""; Flags: postinstall shellexec skipifsilent nowait unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Stu-Stu-Studio.vst3"
