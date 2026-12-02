# Third-party notices

These source dependencies are vendored at fixed revisions; building does not download dependencies. Licenses for dr_libs and stb are included in the respective source files; nlohmann/json has its accompanying MIT license.

| Dependency | Revision | License |
|---|---|---|
| [dr_libs](https://github.com/mackron/dr_libs) (dr_wav, dr_mp3, dr_flac) | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | Public domain or MIT-0 |
| [stb_vorbis](https://github.com/nothings/stb) | `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | Public domain or MIT |
| [nlohmann/json](https://github.com/nlohmann/json), v3.11.3 | `9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03` | MIT |
| [miniz](https://github.com/richgel999/miniz/releases/tag/3.1.0), v3.1.0 | Upstream amalgamated release | MIT |

SHA256 of vendored files as checked out on Windows:

```text
dr_flac.h         0F210DCD1FE1691CB47FECF8898D9130A896BBE7A2F87AC15D01E1F720D29BA5
dr_mp3.h          F43895F7103CF10242B74AC759611F3EC5653D6D4FC3B497B6B8E00C7D4E3A5A
dr_wav.h          08BB7190ABDE1C7D7B489C023A647C3034FE4A7DADA19EB281C0BF1481DC8B88
json_LICENSE.MIT  6F48A03625699EEA99E599744EFEA0BF9C9DD67A669E65554DF1CD726B8A2477
json.hpp          853B2EB3BF7632C949F4A2DD6FB8A629C5FF25CC0059D29C7D21915DC719487F
stb_vorbis.c      170ACF9CAD2C436EBA8919CC986168A9C70214BE984994B9E857FE508508E02E
```

Keythock is an independent implementation inspired by Thock and supports Mechvibes pack formats for local compatibility. The included Hayyoth preset adapts the community [keyboard](https://mechvibes.com/sound-packs/hayyoth-s-keyboard) and [mouse](https://mechvibes.com/sound-packs/hayyoth-s-mouse) packs by М С. Mechvibes lists the packs as MIT. The attribution and license text are in `assets/skins/default/LICENSE`. Keythock generates its synthetic fallback clicks.
