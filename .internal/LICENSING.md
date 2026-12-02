# Licensing and redistribution

## Project license

Original VISOR Native Video code is declared under GPL-3.0-only. The complete license text is in [LICENSE](../LICENSE). Confirm contributor rights and provenance before accepting outside contributions.

## Components used by the release

| Component | Version or build | License and distribution |
| --- | --- | --- |
| VISOR Native Video | Project release source | GPL-3.0-only. Source and license are included in the ZIP. |
| OBS Studio and libobs API | OBS Studio 33.0.3, commit `f2aa9ce` | OBS Studio is GPL-2.0-or-later. OBS is the host and is not bundled in the plugin ZIP. |
| FFmpeg libraries | FFmpeg n8.1.2, from the OBS Windows x64 dependency bundle dated 2026-10-23 | `avcodec_license()` reports GPL version 3 or later. `avcodec_configuration()` reports `--enable-gpl` and `--enable-version3`. The plugin imports `avcodec`, `avutil`, and `swscale` libraries supplied by OBS at runtime. Those DLLs and their source are not included in the plugin ZIP. |
| Windows networking and graphics APIs | Windows SDK 10.0.28000.0, Winsock and GDI+ | Operating system APIs. No Windows SDK binaries are bundled. |
| Microsoft C/C++ runtime | MSVC 19.51.36248.0, x64 | The plugin uses the runtime configuration in the OBS environment. No runtime installer is bundled. |

The OBS 33.0.3 Windows x64 archive used for validation had SHA-256 `18A68C325ADBDA6F6082D5281021A8D1E35A6432842800618E8690B71925C107`. The pinned OBS x64 dependency archive had SHA-256 `7508972A867A0EF68C26CD8BDBA61FD999EDD0A92FA9EB9585774DE9BF51BFBE`.

## Included notices and source

The release ZIP includes the plugin source, GPL-3.0-only license text, installation instructions, and this third-party inventory. See [third-party notices](../THIRD_PARTY_NOTICES.md) for upstream project links.

The ZIP does not include OBS or FFmpeg binaries. Users must install the matching OBS release, which supplies the runtime libraries. The ZIP is not a complete corresponding-source distribution for OBS, FFmpeg, or all transitive libraries in the OBS dependency bundle. Anyone redistributing the combined software should review the applicable notices, source and relinking requirements for their distribution.

## Codec patent review

The GPL license addresses copyright permissions. It does not grant patent licenses for H.264 or H.265. Patent obligations can depend on jurisdiction, use, and distribution model. Those obligations have not been evaluated for a public release.

## Excluded viewer projects

The separate VISOR VLC plugin and FFplay viewer were used only to inspect documented feed behavior and troubleshooting information. Their source code, executables, and libraries are not included in this project or release ZIP. The FFplay executable's build provenance did not match its adjacent README, so it was not used as a dependency.
