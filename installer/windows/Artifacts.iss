; Artifacts for Windows: the six plug-ins (VST3) into the shared VST3 folder, where every DAW looks for them.
; Built by the GitHub workflow:  ISCC /DSrc=<folder with the .vst3 bundles> /DOutDir=<where> Artifacts.iss
; Run it again to update: it replaces the plug-ins in place. Uninstall from Windows' Settings > Apps.

#ifndef Src
  #define Src "..\..\out"
#endif
#ifndef OutDir
  #define OutDir "."
#endif

[Setup]
AppId={{6D1E2A57-3F0B-4C9E-9B7A-5A1F0C3D2E71}
AppName=Artifacts
AppVerName=Artifacts (Reluctant Astronaut)
AppPublisher=Reluctant Astronaut
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
Uninstallable=yes
UninstallDisplayName=Artifacts (Reluctant Astronaut plug-ins)
CreateUninstallRegKey=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#OutDir}
OutputBaseFilename=Artifacts-for-Windows
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Messages]
WelcomeLabel2=This puts the six Artifacts plug-ins on this PC: Console 1073, Kintsugi, Duality, Equanimity, Samadhi and Metta (VST3, for Cubase, Studio One, Reaper and the other VST3 hosts).%n%nClose your DAW first. If you are updating, the new versions replace the old ones.

[InstallDelete]
; the plug-ins' old copies, and a name one of them had before
Type: filesandordirs; Name: "{commoncf64}\VST3\Equanimity-1A.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Anemoia.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Console RA-1.vst3"

[Files]
Source: "{#Src}\Console 1073.vst3\*"; DestDir: "{commoncf64}\VST3\Console 1073.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Kintsugi.vst3\*";     DestDir: "{commoncf64}\VST3\Kintsugi.vst3";     Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Duality.vst3\*";      DestDir: "{commoncf64}\VST3\Duality.vst3";      Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Equanimity.vst3\*";   DestDir: "{commoncf64}\VST3\Equanimity.vst3";   Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Samadhi.vst3\*";      DestDir: "{commoncf64}\VST3\Samadhi.vst3";      Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Metta.vst3\*";        DestDir: "{commoncf64}\VST3\Metta.vst3";        Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Console 1073.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Console RA-1.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Kintsugi.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Duality.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Anemoia.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Equanimity.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Samadhi.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Metta.vst3"

[Run]
Filename: "{commoncf64}\VST3"; Description: "Show the VST3 folder"; Flags: postinstall shellexec skipifsilent unchecked
