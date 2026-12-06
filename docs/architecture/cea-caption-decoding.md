# CEA caption decoding

`umbra::text::CeaDecoder` accepts ATSC `cc_data` triplets in presentation order. Its snapshots identify the
608 channel or 708 service and carry a presentation timestamp. The TS and MP4 demuxers
extract `cc_data` from H.264 and HEVC SEI and emit timed metadata. TS accepts Annex B NAL units; MP4 accepts
length-prefixed NAL units. The source router decodes these into caption tracks, but does not yet reorder the
metadata by presentation time, so B-frame streams can produce incorrect captions.

CEA-608 uses a 32-column by 15-row screen. The decoder handles pop-on, roll-up, paint-on, erase, carriage
return, PAC positioning, tab offsets, special characters and repeated controls. CEA-708 assembles bounded
DTVCC packets, dispatches service blocks, tracks the eight windows and decodes basic characters, the G1
Latin-1 set, window anchors, and defined G2 characters from EXT1. Reserved G2 values and unsupported G3 characters are ignored;
the G3 CC-logo has no faithful Unicode mapping here and is not substituted with a visually different glyph.
The G2 transparent-space and non-breaking transparent-space characters are approximated as U+0020 and U+00A0.
Because snapshots contain plain text, this approximation cannot preserve their transparent pen/background
styling semantics. Unsupported C0/C1 commands and extended C2/C3 commands skip their specified parameters
within the service block; effects of C2/C3 commands are not decoded.

For 708 snapshots, `row` and `column` retain the raw vertical and horizontal window anchors.
`relative_positioning` distinguishes relative coordinates (0–99) from absolute coordinates
(vertical 0–74, horizontal 0–209); `anchor_point` retains the DefineWindow anchor-point nibble
(0–8 for the top/middle/bottom by left/center/right positions). Window dimensions are cell counts.
The source router currently copies the raw anchors into text cues without applying their coordinate
system or anchor point, so correct 708 window placement is not yet implemented.

The 608 transparent space is represented as a non-breaking space in plain-text snapshots; transparency
and other cell styling are not preserved.

The decoder returns snapshots rather than modifying a player track. The source router exposes each channel or
service as a separate caption track and translates each snapshot into the text cue model. The current cue
duration is provisional; full edit-based cue lifetime, 608 grid positioning, and styling remain to be implemented.
