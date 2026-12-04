# Source and asset setup

This code snapshot and its release asset bundles match version **1.0.36**.
Matching downloads are attached to the
[v1.0.36 release](https://github.com/dakotamodding/WingDevelopment/releases/tag/v1.0.36).

## Layout

Set up the official SML 3.12.1 starter project with CSS engine 5.6.1 build 87 and
Wwise 2025.1.6.9117. Obtain these dependencies separately using the Satisfactory
modding documentation: https://docs.ficsit.app/satisfactory-modding/latest/

Place this repository at `Mods/GameFeatures/WingDevelopment` in that project.
Keep the plugin folder and native module name unchanged. For the matching tag,
download the explicitly named **RequiredAssets** attachment, not GitHub's automatic
source-code ZIP. The automatic ZIP contains the Git-tracked files only.

Download the attachments directly:

- [Required assets](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/WingDevelopment-RequiredAssets-1.0.36.zip)
- [Editable art and Blender projects](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/WingDevelopment-EditableArt-1.0.36.zip)
- [SHA-256 checksums](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/SHA256SUMS.txt)

Save them under `dist` in the plugin folder. Alternatively, use GitHub CLI:

```powershell
gh release download v1.0.36 --repo dakotamodding/WingDevelopment --dir ./dist --pattern 'WingDevelopment-RequiredAssets-1.0.36.zip' --pattern 'SHA256SUMS.txt'
# Optional editable source art:
gh release download v1.0.36 --repo dakotamodding/WingDevelopment --dir ./dist --pattern 'WingDevelopment-EditableArt-1.0.36.zip'
```

Extract the required archive into this plugin directory:

```text
WingDevelopment/
  Source/
  Config/
  Content/                  # required archive
  Resources/                # required archive
  Audio/GeneratedSoundBanks/ # required archive
  WingDevelopment.uplugin
```

The optional EditableArt archive adds curated `SourceArt` and `Scripts/Assets`
inputs, including editable Blender projects and original wing recordings. The Blender
projects use cleaned publishing copies with reference images and unused game textures
removed; the working source files remain untouched. It does not contain the historical authoring scripts or the full Wwise
project. The native code is readable without either archive.

`asset-bundles.json` records attachment hashes and paths. To inspect and verify an
archive without extracting it, run:

```powershell
./tools/Restore-Assets.ps1 -ArchivePath ./dist/WingDevelopment-RequiredAssets-1.0.36.zip
```

Add `-Extract` to install it into this plugin directory. The helper checks hashes
and ZIP paths and refuses to overwrite existing files with different contents.
It never downloads dependencies or changes the starter project's settings.

## Audio cooking

In an isolated development project's `Config/DefaultGame.ini`, point the Wwise
generated-bank database at the extracted directory. Keep all other SDK/game audio
settings, including its stock Init asset, intact:

```ini
[/Script/AkAudio.AkSettings]
RootOutputPath=(Path="../Mods/GameFeatures/WingDevelopment/Audio/GeneratedSoundBanks")

[/Script/WwisePackaging.WwisePackagingSettings]
bPackageAsBulkData=True
```

The required bundle supplies Windows cooking inputs for `DakotaGlider_Soundbank`
and `WingDevelopment_ADA_Soundbank`, with embedded media and their established IDs.
It does not supply an Init bank. Windows covers Steam/Epic clients; LinuxServer is
a dedicated-server target, not a Linux game client or a new Linux voice bank.
Do not regenerate or distribute a replacement stock Init bank.

Optional Wwise work units preserve their IDs and reference the development
project's default bus/conversion objects. They are not a standalone Wwise project;
regeneration needs the matching authoring setup and is separate from cooking the
provided banks. The local ADA bank already has the game-compatible project ID.
Keep `ProjectInfo.json`, `PlatformInfo.json`, `PluginInfo.json` and `Init.json` in
the supplied layout. Missing `PluginInfo.json` prevents Wwise from recognizing
the platform even when its bank files exist.

## Build and validation status

Generate the starter project's solution, build its Development Editor target, and
use Alpakit Release with Shipping targets Windows, WindowsServer and LinuxServer.
Windows includes both Steam and Epic binaries. Do not include this repository's
`dist` directory in the playable mod.

On December 4, 2026, a clean project exported from official SML 3.12.1 commit
`0170e5feece4bebcb4baa2ec4806587300160285` passed:

- A fresh Development Editor build and persisted asset/native checks.
- Shipping builds and cooking for Steam, Epic, WindowsServer and LinuxServer.
- Merged archive inspection: four native binaries, all 17 ADA messages/events,
  Vector Wings assets/icon, and both custom soundbanks. No stock Init bank,
  source audio, debug symbols or obsolete fuel recipes were shipped.

Only the publishing code/configuration and RequiredAssets ZIP were restored.
The separately supplied Wwise SDK integration and installed CSS engine/toolchain
were prerequisites. No working mod files or project build caches were copied.
The optional EditableArt ZIP was absent. The check identified and fixed missing
`PluginInfo.json` in RequiredAssets; use the hashes in the current catalog.

Unreal adaptive unity does not support ZIP-exported source working sets. If using
an exported starter rather than a Git checkout, pass `-DisableAdaptiveUnity` to
UnrealBuildTool; through Alpakit/RunUAT, use `-ubtargs=-DisableAdaptiveUnity`.
This changes compile grouping, not the source or packaged feature set.

This validates rebuilding and packaging, not gameplay on all platforms. Only
Windows Steam has confirmed gameplay testing for this update. Nothing was
installed or published during the clean build.
