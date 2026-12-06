# Native dependency advisory review

This is the 5 December 2026 review for issue #615. It compares FFmpeg 9.0.2
and OpenSSL 3.5.4 with the upgraded FFmpeg 9.1 and OpenSSL 3.5.10 overlays.
The [overlay recipes](../cmake/ports/README.md) pin the sources. The FFmpeg
host tool `ffmpeg-bin2c` is also pinned to 9.1.

The review combines 118 FFmpeg and 71 OpenSSL matches from exact-commit OSV
queries with 52 additional FFmpeg identifiers from an NVD CPE query. An
NVD-only identifier here is absent from that OSV query, not necessarily
absent from OSV itself. Advisory database matching can over-report or miss
findings. Severity is the recorded CVSS base severity, not necessarily the
upstream project's severity rating. CVSS versions and assessors may differ.

The [FFmpeg port](../cmake/ports/ffmpeg/portfile.cmake) disables network,
protocols, programs, and avfilter. It starts with `--disable-everything` and
enables only the [listed components](../cmake/ports/ffmpeg/components.txt).
The macOS arm64 build's generated configuration was checked; the old port
used the same exclusions. This is build-specific evidence, not proof about
other configurations. Enabled code may still be unreachable in Lux; turned off
entry points can share internal code with enabled components.

An exemption in this document means a scoped review observation, not an
automated scanner waiver. The native scan does not accept Git exemptions:
the same commit can be used by different ports and triplets. Do not waive
an unverified finding. Recheck these observations after changing versions,
build features, advisory data, or triplets.

## FFmpeg priority findings

The table covers every high or critical FFmpeg finding in the two input sets.
For 9.0.2, an NVD range or an OSV commit match is advisory evidence, not
proof that Lux reaches the flaw. The component column describes the inspected
macOS arm64 configuration unless it explicitly says otherwise.

The NVD descriptions for CVE-2026-125201 and CVE-2026-125203 exclude 9.0.2,
while one OSV Git range includes that commit. Treat the old version as
uncertain rather than resolving the conflict by assumption.

| Advisory | Severity | Inspected component / status | 9.1 evidence |
|---|---|---|---|
| [CVE-2026-107696](https://osv.dev/vulnerability/CVE-2026-107696) | High 7.1 | RTSP demuxer and network turned off; protocol-helper reachability not established. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125181](https://osv.dev/vulnerability/CVE-2026-125181) | High 7.3 | FLIC decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125201](https://osv.dev/vulnerability/CVE-2026-125201) | High 7.3 | Vulkan turned off; 9.0.2 affected range conflicts. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125202](https://osv.dev/vulnerability/CVE-2026-125202) | High 7.3 | VAAPI turned off; HEVC software decoder is enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125203](https://osv.dev/vulnerability/CVE-2026-125203) | High 8.5 | Cook decoder turned off; 9.0.2 affected range conflicts. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125204](https://osv.dev/vulnerability/CVE-2026-125204) | High 7.3 | libwebp encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125208](https://osv.dev/vulnerability/CVE-2026-125208) | High 7.3 | V4L2 encoder not enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125210](https://osv.dev/vulnerability/CVE-2026-125210) | High 7.3 | libaribcaption decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125211](https://osv.dev/vulnerability/CVE-2026-125211) | High 7.3 | libaribcaption decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125212](https://osv.dev/vulnerability/CVE-2026-125212) | High 7.3 | VideoToolbox and encoders turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125213](https://osv.dev/vulnerability/CVE-2026-125213) | High 7.3 | PSD decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125214](https://osv.dev/vulnerability/CVE-2026-125214) | High 7.3 | Blu-ray PCM decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125218](https://osv.dev/vulnerability/CVE-2026-125218) | High 7.3 | APNG encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125219](https://osv.dev/vulnerability/CVE-2026-125219) | High 7.3 | VDPAU turned off; HEVC software decoder is enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125222](https://osv.dev/vulnerability/CVE-2026-125222) | High 7.3 | HAP decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125227](https://osv.dev/vulnerability/CVE-2026-125227) | High 7.3 | JPEG coded-bitstream writer; shared-code reachability unassessed. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125229](https://osv.dev/vulnerability/CVE-2026-125229) | High 8.5 | Huffyuv and FFVHUFF decoders turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125233](https://osv.dev/vulnerability/CVE-2026-125233) | High 8.5 | DVB subtitle encoder not enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125235](https://osv.dev/vulnerability/CVE-2026-125235) | High 7.3 | QSV turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125239](https://osv.dev/vulnerability/CVE-2026-125239) | High 7.3 | DXVA2 turned off; HEVC software decoder is enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125241](https://osv.dev/vulnerability/CVE-2026-125241) | High 7.3 | FLIC decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125248](https://osv.dev/vulnerability/CVE-2026-125248) | High 7.3 | Vulkan and encoders turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125249](https://osv.dev/vulnerability/CVE-2026-125249) | High 7.3 | Vulkan turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125250](https://osv.dev/vulnerability/CVE-2026-125250) | High 8.5 | GIF encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125251](https://osv.dev/vulnerability/CVE-2026-125251) | High 7.3 | VVC decoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125256](https://osv.dev/vulnerability/CVE-2026-125256) | High 7.3 | RISC-V Huffyuv encoder; encoder turned off on inspected macOS build. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125257](https://osv.dev/vulnerability/CVE-2026-125257) | High 7.3 | Nellymoser encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125259](https://osv.dev/vulnerability/CVE-2026-125259) | High 8.5 | ProRes encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125260](https://osv.dev/vulnerability/CVE-2026-125260) | High 7.3 | EXR encoder turned off. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125262](https://osv.dev/vulnerability/CVE-2026-125262) | High 8.5 | LCEVC decoder not enabled. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-125269](https://osv.dev/vulnerability/CVE-2026-125269) | High 7.3 | h264_metadata bitstream filter turned off; shared code not fully assessed. | No OSV match for 9.1; fix not independently verified. |
| [CVE-2026-145314](https://osv.dev/vulnerability/CVE-2026-145314) | High 7.2 | MPEG-1/2 video decoder turned off; NVD lists 9.1 as fixed. | NVD lists 9.1 as fixed. |
| [CVE-2025-25469](https://nvd.nist.gov/vuln/detail/CVE-2025-25469) | High 8.8 | IAMF utility; old and new release applicability unverified. | Date-based Git CPE is ambiguous; inspect fix ancestry. |
| [CVE-2026-125196](https://nvd.nist.gov/vuln/detail/CVE-2026-125196) | High 7.8 | liboapv turned off; encoders not enabled. | NVD lists through 9.0.2; fix not independently verified. |
| [CVE-2026-135706](https://nvd.nist.gov/vuln/detail/CVE-2026-135706) | High 7.8 | libmodplug turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135709](https://nvd.nist.gov/vuln/detail/CVE-2026-135709) | High 7.8 | OGG muxer turned off; OGG demuxer is enabled. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135722](https://nvd.nist.gov/vuln/detail/CVE-2026-135722) | High 8.5 | WAV muxer turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135723](https://nvd.nist.gov/vuln/detail/CVE-2026-135723) | High 7.8 | IMF demuxer turned off; shared helper reachability unassessed. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135725](https://nvd.nist.gov/vuln/detail/CVE-2026-135725) | High 8.5 | RTMP protocol turned off; shared helper reachability unassessed. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135734](https://nvd.nist.gov/vuln/detail/CVE-2026-135734) | High 8.5 | deflicker filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135736](https://nvd.nist.gov/vuln/detail/CVE-2026-135736) | Critical 9.8 | deband filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135737](https://nvd.nist.gov/vuln/detail/CVE-2026-135737) | High 8.5 | tmidequalizer filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135738](https://nvd.nist.gov/vuln/detail/CVE-2026-135738) | High 8.5 | signalstats filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135739](https://nvd.nist.gov/vuln/detail/CVE-2026-135739) | High 8.3 | scale filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135740](https://nvd.nist.gov/vuln/detail/CVE-2026-135740) | High 8.5 | readeia608 filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135742](https://nvd.nist.gov/vuln/detail/CVE-2026-135742) | High 8.7 | zmq and azmq filters; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |
| [CVE-2026-135743](https://nvd.nist.gov/vuln/detail/CVE-2026-135743) | Critical 9.2 | dynaudnorm filter; avfilter turned off. | NVD describes versions before 9.1; fix not independently verified. |

## FFmpeg enabled or shared paths

These medium-severity findings deserve review even where the precise Lux
trigger remains unverified. A source comparison is evidence of a fix, not
proof that a particular input reaches the old code.

| Advisory | Severity | Scope and disposition |
|---|---|---|
| [CVE-2026-107678](https://osv.dev/vulnerability/CVE-2026-107678) | Medium 5.7 | MOV demuxer enabled; [9.1 source](https://github.com/FFmpeg/FFmpeg/blob/n9.1/libavutil/encryption_info.c) uses iterative cleanup. |
| [CVE-2026-125183](https://osv.dev/vulnerability/CVE-2026-125183) | Medium 6.8 | HEVC decoder enabled; 9.1 source contains the [PPS parsing fix](https://github.com/FFmpeg/FFmpeg/commit/f9f732b444a2fc27dcc4fe52084d3d435f827864). |
| [CVE-2026-125185](https://osv.dev/vulnerability/CVE-2026-125185) | Medium 6.8 | HEVC decoder enabled; T.35 reachability unverified. 9.1 source contains the [film-grain fix](https://github.com/FFmpeg/FFmpeg/commit/b8daf520dd03f6139aa053acb768f3c4594599d9). |
| [CVE-2026-125221](https://osv.dev/vulnerability/CVE-2026-125221) | Medium 6.8 | FLAC parser enabled; 9.1 source contains the [recursion fix](https://github.com/FFmpeg/FFmpeg/commit/972fe1ccd326538fe9a6b5d5094b7880b5443429). |
| [CVE-2026-125223](https://nvd.nist.gov/vuln/detail/CVE-2026-125223) | Medium 5.7 | VP9 decoder enabled; 9.1 source routes the described tile error through CBS cleanup. |
| [CVE-2026-125253](https://osv.dev/vulnerability/CVE-2026-125253) | Medium 5.8 | VP9 coded-bitstream code; advisory requires a 32-bit build. Other triplets are unverified; 9.1 source contains the [bounds fix](https://github.com/FFmpeg/FFmpeg/commit/6280907da48c4dd78f95ef5c713a29c7702153a3). |
| [CVE-2026-135724](https://nvd.nist.gov/vuln/detail/CVE-2026-135724) | Medium 5.7 | MOV demuxer enabled; HEIF allocation-failure path unverified. The upstream fix commit is an ancestor of 9.1. |
| [CVE-2026-135733](https://nvd.nist.gov/vuln/detail/CVE-2026-135733) | Medium 6.9 | The zmq filters require avfilter, turned off locally. The [9.1 source](https://github.com/FFmpeg/FFmpeg/blob/n9.1/libavfilter/f_zmq.c) still binds to all interfaces by default; it lacks the [upstream fix](https://github.com/FFmpeg/FFmpeg/commit/d3f2940e0eac5288c040f5b04e264692b6c61cd4). NVD's description includes 9.1 but its CPE excludes it. |

For the VP9 cleanup, compare the [upstream fix](https://github.com/FFmpeg/FFmpeg/commit/bcce3232016695f5e482867519c45727a0a2a2c9)
with the [9.1 source](https://github.com/FFmpeg/FFmpeg/blob/n9.1/libavcodec/vp9.c).
The [HEIF fix](https://github.com/FFmpeg/FFmpeg/commit/403b3c294f765a0a3395cb3ffb72e23d8633cb56)
is an ancestor of the 9.1 tag according to the GitHub compare API.

## Remaining FFmpeg findings

The following identifiers have not had their code paths or individual 9.1
fixes verified. Grouping by severity does not exempt them. The 9.0.2 OSV
query matched the first groups; the remaining groups were returned by the
NVD 9.0.2 CPE query. The two 2025 Git-master advisories use date-based CPE
ranges, so their applicability to a release tag is uncertain.

| Source and severity | Identifiers |
|---|---|
| OSV Medium | [CVE-2026-107675](https://osv.dev/vulnerability/CVE-2026-107675), [CVE-2026-107676](https://osv.dev/vulnerability/CVE-2026-107676), [CVE-2026-107677](https://osv.dev/vulnerability/CVE-2026-107677), [CVE-2026-125064](https://osv.dev/vulnerability/CVE-2026-125064), [CVE-2026-125065](https://osv.dev/vulnerability/CVE-2026-125065), [CVE-2026-125066](https://osv.dev/vulnerability/CVE-2026-125066), [CVE-2026-125067](https://osv.dev/vulnerability/CVE-2026-125067), [CVE-2026-125068](https://osv.dev/vulnerability/CVE-2026-125068), [CVE-2026-125069](https://osv.dev/vulnerability/CVE-2026-125069), [CVE-2026-125070](https://osv.dev/vulnerability/CVE-2026-125070), [CVE-2026-125071](https://osv.dev/vulnerability/CVE-2026-125071), [CVE-2026-125072](https://osv.dev/vulnerability/CVE-2026-125072), [CVE-2026-125073](https://osv.dev/vulnerability/CVE-2026-125073), [CVE-2026-125095](https://osv.dev/vulnerability/CVE-2026-125095), [CVE-2026-125096](https://osv.dev/vulnerability/CVE-2026-125096), [CVE-2026-125097](https://osv.dev/vulnerability/CVE-2026-125097), [CVE-2026-125098](https://osv.dev/vulnerability/CVE-2026-125098), [CVE-2026-125099](https://osv.dev/vulnerability/CVE-2026-125099), [CVE-2026-125100](https://osv.dev/vulnerability/CVE-2026-125100), [CVE-2026-125101](https://osv.dev/vulnerability/CVE-2026-125101), [CVE-2026-125102](https://osv.dev/vulnerability/CVE-2026-125102), [CVE-2026-125103](https://osv.dev/vulnerability/CVE-2026-125103), [CVE-2026-125104](https://osv.dev/vulnerability/CVE-2026-125104), [CVE-2026-125170](https://osv.dev/vulnerability/CVE-2026-125170), [CVE-2026-125171](https://osv.dev/vulnerability/CVE-2026-125171), [CVE-2026-125175](https://osv.dev/vulnerability/CVE-2026-125175), [CVE-2026-125176](https://osv.dev/vulnerability/CVE-2026-125176), [CVE-2026-125177](https://osv.dev/vulnerability/CVE-2026-125177), [CVE-2026-125178](https://osv.dev/vulnerability/CVE-2026-125178), [CVE-2026-125179](https://osv.dev/vulnerability/CVE-2026-125179), [CVE-2026-125180](https://osv.dev/vulnerability/CVE-2026-125180), [CVE-2026-125182](https://osv.dev/vulnerability/CVE-2026-125182), [CVE-2026-125184](https://osv.dev/vulnerability/CVE-2026-125184), [CVE-2026-125186](https://osv.dev/vulnerability/CVE-2026-125186), [CVE-2026-125187](https://osv.dev/vulnerability/CVE-2026-125187), [CVE-2026-125189](https://osv.dev/vulnerability/CVE-2026-125189), [CVE-2026-125190](https://osv.dev/vulnerability/CVE-2026-125190), [CVE-2026-125191](https://osv.dev/vulnerability/CVE-2026-125191), [CVE-2026-125192](https://osv.dev/vulnerability/CVE-2026-125192), [CVE-2026-125193](https://osv.dev/vulnerability/CVE-2026-125193), [CVE-2026-125194](https://osv.dev/vulnerability/CVE-2026-125194), [CVE-2026-125197](https://osv.dev/vulnerability/CVE-2026-125197), [CVE-2026-125199](https://osv.dev/vulnerability/CVE-2026-125199), [CVE-2026-125200](https://osv.dev/vulnerability/CVE-2026-125200), [CVE-2026-125205](https://osv.dev/vulnerability/CVE-2026-125205), [CVE-2026-125207](https://osv.dev/vulnerability/CVE-2026-125207), [CVE-2026-125215](https://osv.dev/vulnerability/CVE-2026-125215), [CVE-2026-125216](https://osv.dev/vulnerability/CVE-2026-125216), [CVE-2026-125217](https://osv.dev/vulnerability/CVE-2026-125217), [CVE-2026-125220](https://osv.dev/vulnerability/CVE-2026-125220), [CVE-2026-125224](https://osv.dev/vulnerability/CVE-2026-125224), [CVE-2026-125225](https://osv.dev/vulnerability/CVE-2026-125225), [CVE-2026-125226](https://osv.dev/vulnerability/CVE-2026-125226), [CVE-2026-125230](https://osv.dev/vulnerability/CVE-2026-125230), [CVE-2026-125231](https://osv.dev/vulnerability/CVE-2026-125231), [CVE-2026-125232](https://osv.dev/vulnerability/CVE-2026-125232), [CVE-2026-125234](https://osv.dev/vulnerability/CVE-2026-125234), [CVE-2026-125236](https://osv.dev/vulnerability/CVE-2026-125236), [CVE-2026-125237](https://osv.dev/vulnerability/CVE-2026-125237), [CVE-2026-125238](https://osv.dev/vulnerability/CVE-2026-125238), [CVE-2026-125240](https://osv.dev/vulnerability/CVE-2026-125240), [CVE-2026-125242](https://osv.dev/vulnerability/CVE-2026-125242), [CVE-2026-125243](https://osv.dev/vulnerability/CVE-2026-125243), [CVE-2026-125245](https://osv.dev/vulnerability/CVE-2026-125245), [CVE-2026-125246](https://osv.dev/vulnerability/CVE-2026-125246), [CVE-2026-125247](https://osv.dev/vulnerability/CVE-2026-125247), [CVE-2026-125252](https://osv.dev/vulnerability/CVE-2026-125252), [CVE-2026-125254](https://osv.dev/vulnerability/CVE-2026-125254), [CVE-2026-125255](https://osv.dev/vulnerability/CVE-2026-125255), [CVE-2026-125258](https://osv.dev/vulnerability/CVE-2026-125258), [CVE-2026-125261](https://osv.dev/vulnerability/CVE-2026-125261), [CVE-2026-125263](https://osv.dev/vulnerability/CVE-2026-125263), [CVE-2026-125264](https://osv.dev/vulnerability/CVE-2026-125264), [CVE-2026-125265](https://osv.dev/vulnerability/CVE-2026-125265), [CVE-2026-125266](https://osv.dev/vulnerability/CVE-2026-125266), [CVE-2026-125268](https://osv.dev/vulnerability/CVE-2026-125268), [CVE-2026-125270](https://osv.dev/vulnerability/CVE-2026-125270) |
| OSV Low | [CVE-2026-125188](https://osv.dev/vulnerability/CVE-2026-125188), [CVE-2026-125195](https://osv.dev/vulnerability/CVE-2026-125195), [CVE-2026-125198](https://osv.dev/vulnerability/CVE-2026-125198), [CVE-2026-125206](https://osv.dev/vulnerability/CVE-2026-125206) |
| NVD Medium | [CVE-2025-25468](https://nvd.nist.gov/vuln/detail/CVE-2025-25468), [CVE-2026-125172](https://nvd.nist.gov/vuln/detail/CVE-2026-125172), [CVE-2026-125173](https://nvd.nist.gov/vuln/detail/CVE-2026-125173), [CVE-2026-135703](https://nvd.nist.gov/vuln/detail/CVE-2026-135703), [CVE-2026-135704](https://nvd.nist.gov/vuln/detail/CVE-2026-135704), [CVE-2026-135705](https://nvd.nist.gov/vuln/detail/CVE-2026-135705), [CVE-2026-135707](https://nvd.nist.gov/vuln/detail/CVE-2026-135707), [CVE-2026-135708](https://nvd.nist.gov/vuln/detail/CVE-2026-135708), [CVE-2026-135710](https://nvd.nist.gov/vuln/detail/CVE-2026-135710), [CVE-2026-135711](https://nvd.nist.gov/vuln/detail/CVE-2026-135711), [CVE-2026-135712](https://nvd.nist.gov/vuln/detail/CVE-2026-135712), [CVE-2026-135713](https://nvd.nist.gov/vuln/detail/CVE-2026-135713), [CVE-2026-135714](https://nvd.nist.gov/vuln/detail/CVE-2026-135714), [CVE-2026-135715](https://nvd.nist.gov/vuln/detail/CVE-2026-135715), [CVE-2026-135716](https://nvd.nist.gov/vuln/detail/CVE-2026-135716), [CVE-2026-135718](https://nvd.nist.gov/vuln/detail/CVE-2026-135718), [CVE-2026-135721](https://nvd.nist.gov/vuln/detail/CVE-2026-135721), [CVE-2026-135726](https://nvd.nist.gov/vuln/detail/CVE-2026-135726), [CVE-2026-135727](https://nvd.nist.gov/vuln/detail/CVE-2026-135727), [CVE-2026-135728](https://nvd.nist.gov/vuln/detail/CVE-2026-135728), [CVE-2026-135729](https://nvd.nist.gov/vuln/detail/CVE-2026-135729), [CVE-2026-135730](https://nvd.nist.gov/vuln/detail/CVE-2026-135730), [CVE-2026-135731](https://nvd.nist.gov/vuln/detail/CVE-2026-135731), [CVE-2026-135732](https://nvd.nist.gov/vuln/detail/CVE-2026-135732), [CVE-2026-135735](https://nvd.nist.gov/vuln/detail/CVE-2026-135735), [CVE-2026-135741](https://nvd.nist.gov/vuln/detail/CVE-2026-135741), [CVE-2026-135744](https://nvd.nist.gov/vuln/detail/CVE-2026-135744), [CVE-2026-135745](https://nvd.nist.gov/vuln/detail/CVE-2026-135745), [CVE-2026-137908](https://nvd.nist.gov/vuln/detail/CVE-2026-137908), [CVE-2026-137909](https://nvd.nist.gov/vuln/detail/CVE-2026-137909), [CVE-2026-137910](https://nvd.nist.gov/vuln/detail/CVE-2026-137910), [CVE-2026-137911](https://nvd.nist.gov/vuln/detail/CVE-2026-137911) |
| NVD Low | [CVE-2026-135717](https://nvd.nist.gov/vuln/detail/CVE-2026-135717), [CVE-2026-135719](https://nvd.nist.gov/vuln/detail/CVE-2026-135719) |

## `OpenSSL` findings

For 70 of the 71 OSV matches, the [OpenSSL 3.5 release notes](https://mirror.openssl-library.org/news/openssl-3.5-notes/)
explicitly identify the fix in a release from 3.5.5 through 3.5.10. The
3.5.10 overlay includes those fixes. Reachability in Lux was not assessed
for every API or protocol. Except where noted, the severity below is the
recorded CVSS severity; OpenSSL may rate the same issue differently.

| First release with upstream fix | Severity | Advisory identifiers |
|---|---|---|
| 3.5.5 | Critical 9.8 in NVD; high 8.8 in OSV | [CVE-2025-15467](https://nvd.nist.gov/vuln/detail/CVE-2025-15467) |
| 3.5.5 | High | [CVE-2025-69419](https://osv.dev/vulnerability/CVE-2025-69419), [CVE-2025-69420](https://osv.dev/vulnerability/CVE-2025-69420), [CVE-2025-69421](https://osv.dev/vulnerability/CVE-2025-69421) |
| 3.5.5 | Medium | [CVE-2025-11187](https://osv.dev/vulnerability/CVE-2025-11187), [CVE-2025-15468](https://osv.dev/vulnerability/CVE-2025-15468), [CVE-2025-15469](https://osv.dev/vulnerability/CVE-2025-15469), [CVE-2025-66199](https://osv.dev/vulnerability/CVE-2025-66199), [CVE-2025-68160](https://osv.dev/vulnerability/CVE-2025-68160), [CVE-2025-69418](https://osv.dev/vulnerability/CVE-2025-69418), [CVE-2026-22795](https://osv.dev/vulnerability/CVE-2026-22795), [CVE-2026-22796](https://osv.dev/vulnerability/CVE-2026-22796) |
| 3.5.6 | High | [CVE-2026-2673](https://osv.dev/vulnerability/CVE-2026-2673), [CVE-2026-28387](https://osv.dev/vulnerability/CVE-2026-28387), [CVE-2026-28388](https://osv.dev/vulnerability/CVE-2026-28388), [CVE-2026-28389](https://osv.dev/vulnerability/CVE-2026-28389), [CVE-2026-28390](https://osv.dev/vulnerability/CVE-2026-28390), [CVE-2026-31790](https://osv.dev/vulnerability/CVE-2026-31790) |
| 3.5.6 | Critical 9.8 in NVD; medium 5.8 in OSV | [CVE-2026-31789](https://nvd.nist.gov/vuln/detail/CVE-2026-31789) |
| 3.5.7 | Critical | [CVE-2026-34182](https://osv.dev/vulnerability/CVE-2026-34182) |
| 3.5.7 | High | [CVE-2026-34180](https://osv.dev/vulnerability/CVE-2026-34180), [CVE-2026-34181](https://osv.dev/vulnerability/CVE-2026-34181), [CVE-2026-34183](https://osv.dev/vulnerability/CVE-2026-34183), [CVE-2026-42764](https://osv.dev/vulnerability/CVE-2026-42764), [CVE-2026-45445](https://osv.dev/vulnerability/CVE-2026-45445), [CVE-2026-45447](https://osv.dev/vulnerability/CVE-2026-45447), [CVE-2026-7383](https://osv.dev/vulnerability/CVE-2026-7383), [CVE-2026-9076](https://osv.dev/vulnerability/CVE-2026-9076) |
| 3.5.7 | Medium | [CVE-2026-42766](https://osv.dev/vulnerability/CVE-2026-42766), [CVE-2026-42767](https://osv.dev/vulnerability/CVE-2026-42767), [CVE-2026-42769](https://osv.dev/vulnerability/CVE-2026-42769), [CVE-2026-45446](https://osv.dev/vulnerability/CVE-2026-45446) |
| 3.5.7 | Low | [CVE-2026-42768](https://osv.dev/vulnerability/CVE-2026-42768), [CVE-2026-42770](https://osv.dev/vulnerability/CVE-2026-42770) |
| 3.5.8 | Critical | [CVE-2026-63073](https://osv.dev/vulnerability/CVE-2026-63073), [CVE-2026-75803](https://osv.dev/vulnerability/CVE-2026-75803) |
| 3.5.8 | High | [CVE-2026-14456](https://osv.dev/vulnerability/CVE-2026-14456), [CVE-2026-14457](https://osv.dev/vulnerability/CVE-2026-14457), [CVE-2026-18798](https://osv.dev/vulnerability/CVE-2026-18798), [CVE-2026-54874](https://osv.dev/vulnerability/CVE-2026-54874), [CVE-2026-63072](https://osv.dev/vulnerability/CVE-2026-63072), [CVE-2026-63075](https://osv.dev/vulnerability/CVE-2026-63075), [CVE-2026-63076](https://osv.dev/vulnerability/CVE-2026-63076) |
| 3.5.8 | Medium | [CVE-2026-63074](https://osv.dev/vulnerability/CVE-2026-63074) |
| 3.5.9 | High | [CVE-2026-54873](https://osv.dev/vulnerability/CVE-2026-54873), [CVE-2026-72897](https://osv.dev/vulnerability/CVE-2026-72897), [CVE-2026-84782](https://osv.dev/vulnerability/CVE-2026-84782), [CVE-2026-84784](https://osv.dev/vulnerability/CVE-2026-84784) |
| 3.5.9 | Medium | [CVE-2026-35189](https://osv.dev/vulnerability/CVE-2026-35189), [CVE-2026-42772](https://osv.dev/vulnerability/CVE-2026-42772), [CVE-2026-75804](https://osv.dev/vulnerability/CVE-2026-75804), [CVE-2026-75805](https://osv.dev/vulnerability/CVE-2026-75805), [CVE-2026-75806](https://osv.dev/vulnerability/CVE-2026-75806) |
| 3.5.9 | Low | [CVE-2026-35191](https://osv.dev/vulnerability/CVE-2026-35191), [CVE-2026-54872](https://osv.dev/vulnerability/CVE-2026-54872), [CVE-2026-54875](https://osv.dev/vulnerability/CVE-2026-54875), [CVE-2026-77696](https://osv.dev/vulnerability/CVE-2026-77696) |
| 3.5.10 | High | [CVE-2026-107493](https://osv.dev/vulnerability/CVE-2026-107493), [CVE-2026-107494](https://osv.dev/vulnerability/CVE-2026-107494), [CVE-2026-107496](https://osv.dev/vulnerability/CVE-2026-107496), [CVE-2026-121482](https://osv.dev/vulnerability/CVE-2026-121482), [CVE-2026-124709](https://osv.dev/vulnerability/CVE-2026-124709), [CVE-2026-84786](https://osv.dev/vulnerability/CVE-2026-84786), [CVE-2026-88823](https://osv.dev/vulnerability/CVE-2026-88823), [CVE-2026-95691](https://osv.dev/vulnerability/CVE-2026-95691), [CVE-2026-95692](https://osv.dev/vulnerability/CVE-2026-95692) |
| 3.5.10 | Medium | [CVE-2026-35190](https://osv.dev/vulnerability/CVE-2026-35190), [CVE-2026-84785](https://osv.dev/vulnerability/CVE-2026-84785), [CVE-2026-88822](https://osv.dev/vulnerability/CVE-2026-88822) |
| 3.5.10 | Low, vendor rating; no published CVSS | [CVE-2026-120666](https://osv.dev/vulnerability/CVE-2026-120666) |

The disposition of [CVE-2026-95690](https://osv.dev/vulnerability/CVE-2026-95690)
is unresolved. Its recorded CVSS score is 5.3, medium. It concerns DTLS
handshake reassembly. OSV associates the 3.5.10 tag commit with a fix, but
the release notes do not list this CVE. The [backport request](https://github.com/openssl/openssl/pull/33729),
which names the 3.5 branch, was open when checked on 5 December 2026. Do
not infer a fix from the tag mapping; confirm the backport and DTLS
reachability.

## Outstanding coverage

- Other triplets and downstream builds need their own component and
  reachability assessment. The host tool contains only `bin2c`, but a
  repository-level advisory match alone does not establish host-tool exposure.
- Most medium and low FFmpeg paths and many 9.1 fixes listed here remain
  unverified. No empty OSV result establishes that every advisory is fixed.
- This review does not cover every native dependency. HarfBuzz 14.6.0 is
  still flagged by the scan; its experimental Wasm shaper was turned off in
  the inspected macOS build, but other builds need separate verification.
- Runtime deployment, release packaging, and source-delivery obligations are
  separate from this advisory review.
