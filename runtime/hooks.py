# SPDX-License-Identifier: MIT
"""GXRE08 revision 0. Addresses refer to the original DOL.

HOOKMAP.md lists how each address was found and the words it expects.
Entry code runs before the first guest instruction, so argument registers
are still the call's. The engine runs neither entry nor exit code when a
body resumes at a call-return point.
"""
from native_hook_codegen import wrap_bodies

ANCHOR_RIGHT, ANCHOR_LEFT, ANCHOR_FILL = 1, 2, 3


def after_dol(output, profile, options):
    extents = ("""    extern void mmx_extents(DrNativeCpu*,u8*);
    mmx_extents(cpu,mem);""", "")

    def module(anchor):
        return (f"""    extern void mmx_context_begin(unsigned);
    extern void mmx_context_end(void);
    mmx_context_begin({anchor});""", "mmx_context_end();")

    hooks = {
        # GXSetProjection: orthographic opens the centered 2D scope,
        # perspective closes it.
        "0x801F0124": ("""    extern void mmx_projection(DrNativeCpu*,u8*);
    mmx_projection(cpu,mem);""", ""),
        # Render layer marker: closes the open scope; the radar layer runs
        # right-anchored with its original extents.
        "0x800339C8": ("""    extern void mmx_layer(DrNativeCpu*,u8*);
    mmx_layer(cpu,mem);""", ""),
        # Render task allocation: the task takes the current module anchor.
        "0x80011F80": ("""    extern void mmx_task_allocate(DrNativeCpu*,u8*);
    mmx_task_allocate(cpu,mem);""", ""),
        # Render task executor: the pool is reset when it returns.
        "0x80011E14": ("", """extern void mmx_tasks_done(void); mmx_tasks_done();"""),
        # Modules whose render tasks follow a window edge.
        "0x8006DD9C": module(ANCHOR_RIGHT),  # field radar (box, overlay, map)
        "0x800F71D4": module(ANCHOR_LEFT),   # battle party status
        "0x800F5DDC": module(ANCHOR_RIGHT),  # battle turn order
        "0x800F57E0": module(ANCHOR_RIGHT),  # battle commands
        "0x8010BA9C": module(ANCHOR_FILL),   # battle-entry transition (EFB copy)
    }
    for address in (
        "0x80013E10",  # projection setter (fov > 0: C_MTXFrustum from 806A8264/68)
        "0x8002BC1C",  # light frustums from 806A9784/88
        "0x8002C8F8",
        "0x80030C44",
        "0x80031C0C",
    ):
        hooks[address] = extents
    wrap_bodies(output, hooks)
    _task_views(output)


def _task_views(output):
    """Run each render task in its anchored view.

    The executor 80011E14 calls task->func(task) with bctrl at 80011E74
    (reached through loc_80011E68) and 80011E88 (loc_80011E7C); r29 holds
    the task. Both calls and the skipped-task path continue at
    loc_80011E8C, where the view is closed.
    """
    begin = 'static void dr_native_body_80011E14(DrNativeCpu* cpu, u8* mem) {'
    edits = {
        'loc_80011E68: ;': 'mmx_task_begin(cpu,mem,r[29]);',
        'loc_80011E7C: ;': 'mmx_task_begin(cpu,mem,r[29]);',
        'loc_80011E8C: ;': 'mmx_task_end(cpu);',
    }
    for path in output.glob('native_[0-9]*.c'):
        source = path.read_text(encoding='utf-8')
        if begin not in source:
            continue
        start = source.index(begin)
        end = source.index('\n}\n', start)
        body = source[start:end]
        for mark, call in edits.items():
            if body.count(mark) != 1:
                raise ValueError('Missing render task executor label ' + mark)
            body = body.replace(mark, mark + '\n    { extern void mmx_task_begin(DrNativeCpu*,u8*,u32);'
                                ' extern void mmx_task_end(DrNativeCpu*); ' + call + ' }')
        if body.count('r[29]') < 3:
            raise ValueError('Unexpected render task executor registers')
        path.write_text(source[:start] + body + source[end:], encoding='utf-8', newline='\n')
        return
    raise ValueError('Missing render task executor 80011E14')
