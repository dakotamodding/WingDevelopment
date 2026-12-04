# Wing Development

![Wing Development promotional artwork showing Flight Wings, Mechanical Wings, Powered Wings and Vector Wings](https://djcportfoliostorage.blob.core.windows.net/moddingmedia/WingDevelopment-Promo-v2.png)

*Promotional artwork; not an in-game screenshot.*

C++ source for Wing Development, a Satisfactory equipment mod with Flight Wings,
Mechanical Wings, Powered Wings and Vector Wings. This snapshot corresponds to
version **1.0.36**.

## Included

- `Source/WingDevelopment`: native gameplay, movement, fuel and grid-powered hover,
  equipment presentation, HUD, ADA delivery, configuration and chat commands.
- `WingDevelopment.uplugin`: plugin metadata and dependencies.
- `Config`: plugin configuration and release target definitions.

The native module is copied in full, including editor helpers and compiled checks
that its declarations reference. Development notes, agent instructions, iteration
history and asset-authoring workbenches are excluded.

## Scope

This repository shares the implementation. It is not a complete playable mod or a
standalone Unreal project. Unreal Content assets, models, textures, source audio,
Wwise banks and other binary assets are not included. Matching assets are supplied separately as versioned GitHub Release attachments:

- `WingDevelopment-RequiredAssets-1.0.36.zip`: Unreal Content, plugin resources and
  mod-owned audio cooking inputs.
- `WingDevelopment-EditableArt-1.0.36.zip`: optional editable Blender projects, current exports,
  original/selected recordings and artwork.

Download both bundles and `SHA256SUMS.txt` from the [v1.0.36 source release](https://github.com/dakotamodding/WingDevelopment/releases/tag/v1.0.36).

- [Required assets](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/WingDevelopment-RequiredAssets-1.0.36.zip)
- [Editable art and Blender projects](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/WingDevelopment-EditableArt-1.0.36.zip)
- [SHA-256 checksums](https://github.com/dakotamodding/WingDevelopment/releases/download/v1.0.36/SHA256SUMS.txt)

Local copies stay in the ignored `dist` directory.
See [BUILDING.md](BUILDING.md) for setup and
[ASSET_NOTICE.md](ASSET_NOTICE.md) for omissions and licensing status.
[asset-bundles.json](asset-bundles.json) pins the matching attachment hashes.
Git LFS is not required.

The Satisfactory starter project, game SDK, engine, SML and Wwise dependencies must
be obtained separately. They are not redistributed here.

## Development baseline

- Satisfactory game build 520140 or newer; gameplay testing used Windows Steam.
- Official SML 3.12.1 starter project.
- CSS Unreal Engine 5.6.1, build 87.
- Wwise 2025.1.6.9117.
- C++20; see `Source/WingDevelopment/WingDevelopment.Build.cs` for dependencies.

Place this plugin folder at `Mods/GameFeatures/WingDevelopment` within a compatible
starter project. Keep that directory name and the native module name unchanged.
Follow [BUILDING.md](BUILDING.md) to restore the matching assets and configure
audio cooking. A clean-project editor build and all-platform Shipping cook passed
using only this source snapshot and the RequiredAssets bundle; see BUILDING.md.
Windows/Epic, WindowsServer and LinuxServer are configured release targets;
compilation does not establish gameplay compatibility on every platform.

## Licensing

The original Wing Development code, documentation and assets in this repository
and its matching release attachments are licensed under the [MIT License](LICENSE).
Copyright (c) 2026 dakotamodding.

Third-party components retain their own licences and notices. This licence does
not grant rights to Satisfactory, Unreal Engine, SML, Wwise, or their content.
Third-party asset notices and intentionally omitted game/SDK content are documented
in [ASSET_NOTICE.md](ASSET_NOTICE.md). Both asset ZIPs include the MIT licence.
