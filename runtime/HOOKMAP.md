# GXRE08 widescreen hook map

GXRE08 revision 0. Addresses refer to the original DOL
(sha256 `9f2f48b4…b32d7`). No decompilation exists for this game: every
address below was found in the DOL (function starts from `dolrecomp
discover-functions`, SDK routines by comparison with a verified SDK build) and
checked at runtime with the development build. Small-data bases come from
`__init_registers` (8000332C): r2 = 806AFCC0, r13 = 806AEA40.

Every hooked address is a function entry preceded by `4E800020` (blr). The
words listed are the entry's first two. Every hook is a no-op when the pixel
aspect is at most 1, except that a stale widening of the frustum extents is
put back.

| Area | Guest address | Hook | How it was found | Expected words / guards | Risks |
|---|---|---|---|---|---|
| 3D view and culling | 806A8264/68, 806A9784/88 (.sdata2) | Written by `mmx_extents` at the entry of every reader: -80/80 times the pixel aspect. The radar camera keeps the original pair. | The only C_MTXFrustum (801D7330) callers are the projection setter 80013E10 (`lfs` @80013ED4/D8) and layer 0 of the layer pass (@80033A98/9C); the second pair is also read by the light frustums (C_MTXLightFrustum 801D70E0) at 8002BC1C, 8002C8F8, 80030C44, 80031C0C. No other reader in the DOL. The recompiler does not fold .sdata2 loads. | Original bits C2A00000/42A00000, our last write, or a value 1..8 times the original (a stale widening from a restored checkpoint). Anything else is left alone. | Wider culling may let more actors run their visible-only updates; nothing observed. A replay reproduces it because the latched view is recorded per field. |
| Readers | 80013E10, 8002BC1C, 8002C8F8, 80030C44, 80031C0C | Entry: `mmx_extents`. | As above. | `9421FF80 7C0802A6`, `9421FE60 7C0802A6`, `9421FEC0 7C0802A6`, `9421FF30 7C0802A6`, `9421FEA0 7C0802A6`. | — |
| Render layers | 800339C8 | Entry: `mmx_layer` closes the open view; layer 11 with the radar camera opens a right-anchored view and selects the original extents. | Task function stored 13 times by 80035984 (layer ids 0..12 at task+8, priorities 34..7); switch table 802A05B8. Layer 11 (case @80033C54) uses view mode 8059D8C4 (3 full, 2 letterbox) and otherwise compares its camera fov at 8059F860 with 512.0 (806A9808) to select the 181 x 127 radar viewport at (433, 272). | `9421FFB0 7C0802A6`. | — |
| 2D views | 801F0124 GXSetProjection | Entry: orthographic (r4 = 1) opens a centered view if none is open; perspective closes it. Ignored inside the radar layer or a task view. | XF 0x1020 projection load @801F0184; every projection in the game passes here (callers 80013E10 x3, 800339C8, 8023C274 THP). | `80A224F0 2C040001`. | 2D drawn under a perspective (none seen) would stretch. |
| Render tasks | 80011F80 (allocate), 80011E14 (execute) | Allocate entry: the task at the pool index (s16 806A7228) takes the anchor of the innermost anchored module running. Executor: generated-source edits at `loc_80011E68`/`loc_80011E7C` (before the two `bctrl` @80011E74/88, r29 = task) open the task's view; `loc_80011E8C` closes it. Executor exit clears the anchors. | Pool 80574D0C, 512 x 64 bytes; buckets 8057CD0C; the executor walks priorities 34..0 and clears both. Module origins were taken from a one-frame dump of every task's queuing call site (development probe, not kept). | `A8AD87E8 3C608057`, `9421FFE0 7C0802A6`. Labels checked at build time. | A task that changes the projection keeps the task's view until it returns. |
| Field radar | 8006DD9C | Module, right. | Per-frame radar function (called through a pointer): queues the box 444,264..604,408 (80035EB8 @8006DF9C), then 8006D5E0 (map) and 8006CE1C (overlay). | `9421FFE0 7C0802A6`. | — |
| Battle party status | 800F71D4 | Module, left. | Queues the LE/WE panel, x 16..248, y 345..364 (dump). Single caller 800F4B30. | `9421FFD0 7C0802A6`. | — |
| Battle turn order | 800F5DDC | Module, right. | Turn bar x 269..593, y 312..365 (dump). Single caller 800F4B38. | `9421FFE0 7C0802A6`. | — |
| Battle commands | 800F57E0 | Module, right. | Command panel x 233..579, y 16..77 (dump). Single caller 800F4B6C. | `9421FFC0 7C0802A6`. | Left of centre at narrow aspects; it moves with the turn bar. |
| Full-width boxes | task 80034618 | A solid box task whose x1 <= 0 and x2 >= 640 runs untransformed (fills the window). | Box helper 80035EB8 stores s16 x1, y1, x2, y2 at task+8..+E (`lha` @8003465C, @800346D0). Cutscene letterbox bars use it. | Task function word at task+4. | Fades drawn by another primitive stay 4:3. |
| NPC dialogue shading | Task 80034148 | The executor cancels the wider perspective for this single draw, then restores the previous view. | 80035C60 stores the vertex pointer at task+10 and mode at +14 (hex). The call to 800130C0 at 80034204 draws four vertices with stride 0x18. | Mode 1, black with alpha 0x7F at the first vertex, corners (±2000, ±2000, 0) in strip order. | The same module queues the speaker. Scaling the module would stretch the model. |
| Not hooked | Target brackets 800D0C8C, menus, dialogue text and speakers, logos, THP movies (8023C274) | Centered. Brackets already sit on their actors in the widened view. | Dump and screenshots. | — | Menu backdrops are pillarboxed. |
