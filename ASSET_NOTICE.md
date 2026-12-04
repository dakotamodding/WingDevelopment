# Assets and dependencies

The original Wing Development code, documentation and assets supplied in this
repository and its matching release attachments are licensed under the MIT License.
See `LICENSE`, included in both asset archives. Copyright (c) 2026 dakotamodding.
This includes the original models, artwork and audio. Third-party components retain
their own licences and notices; MIT does not relicense third-party content.

## Matching release attachments

- `WingDevelopment-RequiredAssets-1.0.36.zip`: uncooked Unreal `Content`, plugin
  `Resources`, and the two mod-owned generated soundbanks with cooking metadata.
- `WingDevelopment-EditableArt-1.0.36.zip`: optional current editable Blender models,
  mesh/animation exports, selected voice files, original and processed wing audio,
  equipment/HUD artwork, material palettes and mod-owned Wwise authoring units.
  It is not needed to read the native code.

Both archives extract into the plugin directory. They are source/development
assets, not the packaged playable mod. See [BUILDING.md](BUILDING.md) for paths.

## Blender publishing copies

The editable archive includes Flight Wings, the shared Mechanical/Powered Wings
frame, and the V011 Vector Wings model and baked export project. Publishing copies
omit packed reference images, unused game-extracted textures and embedded workbench
text. Mesh geometry, UVs, weights, material assignments, rigs and animation data
were checked before cleanup and after save/reload. Original development files are
preserved outside the publishing folder.

## Intentionally omitted

- Old model revisions, backups, alternate takes, previews, concepts and handoffs.
- Extracted base-game materials, stock game banks (including `Init.bnk`), unrelated
  mods, engine binaries, SDK content, and the full shared Wwise project.

The generated-bank bundle includes `Init.json` as authoring/database metadata only.
It contains the local project's default bus and audio-device identifiers; it is not
an Init soundbank and must not be used to replace the game's Init bank.

The HUD's Fuel and Plug Zap icons are from Lucide and retain their ISC notice in
`Resources/ThirdPartyNotices/Lucide-LICENSE.txt` and the optional icon source folder.
Unreal, Satisfactory, SML and Wwise remain separately obtained dependencies under
their respective terms. Publishing this code does not redistribute those products.
