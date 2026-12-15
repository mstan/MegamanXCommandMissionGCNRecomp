/* SPDX-License-Identifier: MIT */
/* Mega Man X: Command Mission widescreen presentation.
 * GXRE08 revision 0. Addresses refer to the original DOL; HOOKMAP.md lists
 * how each was found and the words each hook expects.
 *
 * Model: the EFB stays 640 wide and is stretched to the window.
 *
 * 3D: every perspective in the game is a C_MTXFrustum whose horizontal
 * extents are one of two .sdata2 constant pairs (-80, 80). The same pairs
 * also build the camera-aligned texture projections (C_MTXLightFrustum), so
 * widening the constants widens the view, its culling and those effects
 * together. The four words are written only when they hold the original
 * value, our last write, or a stale widening of it (a checkpoint restored
 * mid-session), and are put back at the original framing.
 *
 * Frames are drawn as 13 render layers; a marker task (800339C8) at the
 * start of each sets its projection and viewport. One presentation scope at
 * most is open at a time and every layer marker closes it:
 *  - the field radar is layer 11 with the radar camera (fov 512) in the
 *    181 x 127 viewport at (433, 272): the layer runs in a right-anchored
 *    view with the original extents, so the radar keeps its shape and
 *    stays at the right edge;
 *  - anywhere else, an orthographic GXSetProjection opens a centered view
 *    (menus, text, the HUD and movies keep their proportions) and the next
 *    perspective closes it.
 *
 * 2D HUD pieces are deferred render tasks: game code allocates a 64-byte
 * task from a per-frame pool (80011F80, index in the halfword at 806A7228)
 * and the executor (80011E14) later calls each task's function. A task
 * allocated while an anchored module runs remembers that anchor by pool
 * index, and the executor runs it in a view anchored the same way, inside
 * the open centered view. Anchored modules: the field radar (8006DD9C,
 * right) and the battle HUD: party status (800F71D4, left), turn order
 * (800F5DDC, right) and commands (800F57E0, right). The battle-entry
 * transition (8010BA9C) draws a copy of the whole EFB in 2D and is
 * stretched to the window. Target brackets over actors (800D0C8C) follow
 * the 3D view and stay centered. The executor
 * clears the pool when it finishes, and so do we. A solid box spanning the
 * full EFB width (fades, cutscene bars) fills the window. */
#include "backend/native_function_abi.h"
#include "backend/native_function_fp.h"
#include "gcnllr/native_ui_view.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define WORD(a) dr_native_memory_read(cpu,mem,(a),4,true,cpu->work)
#define SET(a,v) dr_native_memory_write(cpu,mem,(a),4,(v),true,cpu->work)

/* VI scanout at the original framing: 640 x 448 (every full viewport the
 * game sets is 640 x 448, e.g. 80033A30). */
#define MMX_SCANOUT_W 640u
#define MMX_SCANOUT_H 448u

/* Frustum horizontal extents in .sdata2 (r2 = 806AFCC0). */
enum { EXTENT_SETTER=0, EXTENT_LAYER=2 };
static const u32 extent_address[4]={
    0x806A8264u, 0x806A8268u, /* projection setter 80013E10 (lfs @80013ED4/D8) */
    0x806A9784u, 0x806A9788u, /* layer 0 (@80033A98) and light frustums (@8002BD28...) */
};
static const float extent_base[4]={-80.f,80.f,-80.f,80.f};
#define EXTENT_MAX_SCALE 8.f

/* Layer marker 800339C8(task r3): layer id at task+8 (stored by the
 * registration 80035984). Layer 11 (case 80033C54) selects its viewport
 * from the view mode at 8059D8C4 (3: full, 2: letterbox) and otherwise
 * from its camera fov at 8059F860: 512.0 (.sdata2 806A9808) is the radar. */
#define LAYER_TASK_ID   0x8u
#define LAYER_RADAR     11u
#define VIEW_MODE       0x8059D8C4u
#define SUBCAMERA_FOV   0x8059F860u
#define RADAR_FOV_BITS  0x44000000u /* 512.0f */

#define GX_ORTHOGRAPHIC 1u

/* Render task pool (80011F80): 512 tasks of 64 bytes at 80574D0C; the
 * next index is the s16 at r13-0x7818 (806A7228), clamped to 511. */
#define TASK_POOL       0x80574D0Cu
#define TASK_SIZE       64u
#define TASK_COUNT      512u
#define TASK_NEXT_INDEX 0x806A7228u
#define TASK_FUNCTION   0x4u
/* Solid box task 80034618, queued by 80035EB8(x1, y1, x2, y2, color, ...):
 * s16 x1 at +8, y1 +A, x2 +C, y2 +E (lha @8003465C, @800346D0). */
#define TASK_BOX        0x80034618u
#define BOX_X1          0x8u
#define BOX_X2          0xCu
/* 80035C60 queues a four-vertex strip for 80034148 to draw. */
#define TASK_QUAD       0x80034148u
#define QUAD_VERTICES   0x10u
#define QUAD_MODE       0x14u
#define VERTEX_SIZE     0x18u

enum { ANCHOR_NONE, ANCHOR_RIGHT, ANCHOR_LEFT, ANCHOR_FILL };
#define CONTEXT_DEPTH 8u

enum { SCOPE_NONE, SCOPE_CENTER, SCOPE_RADAR };

static struct {
    u32 written[4];   /* bits of our last write, 0 if none */
    u32 token;        /* UI view token of the open scope */
    u32 scope;        /* SCOPE_* */
    bool radar;       /* inside the radar layer */
    u32 task_token;   /* UI view token of the running task, if anchored */
    bool task_open;
    u8 context[CONTEXT_DEPTH]; /* anchors of the modules queueing tasks */
    u32 context_depth;
    u8 task_anchor[TASK_COUNT];
} view;

static u32 bits_of(float value) { u32 bits; memcpy(&bits,&value,4); return bits; }
static float float_of(u32 bits) { float value; memcpy(&value,&bits,4); return value; }

static float pixel_aspect(void) {
    const float ratio=dr_native_ui_view_pixel_aspect(MMX_SCANOUT_W,MMX_SCANOUT_H);
    return ratio>1.f ? ratio : 1.f;
}

static void scope_close(DrNativeCpu *cpu) {
    if (view.scope==SCOPE_NONE) return;
    view.scope=SCOPE_NONE;
    dr_native_ui_view_end(cpu,view.token);
}

static void scope_open(DrNativeCpu *cpu,u32 kind,float ratio,float anchor) {
    view.token=dr_native_ui_view_begin(cpu,ratio,anchor);
    view.scope=kind;
}

/* Called at the entry of every reader of the extents. The radar's own
 * camera keeps the original extents; everything else is widened. */
void mmx_extents(DrNativeCpu *cpu,u8 *mem) {
    const float ratio=pixel_aspect();
    for (unsigned i=0;i<4;++i) {
        const u32 address=extent_address[i],current=WORD(address);
        const float base=extent_base[i],value=float_of(current);
        const bool original=current==bits_of(base);
        const bool ours=current==view.written[i] ||
            (value/base>1.f && value/base<=EXTENT_MAX_SCALE); /* stale widening */
        if (!original && !ours) continue;
        const float scale=(i<EXTENT_LAYER && view.radar) ? 1.f : ratio;
        const u32 want=bits_of(base*scale);
        if (current!=want) SET(address,want);
        view.written[i]=want;
    }
}

/* Layer marker 800339C8(task r3). */
void mmx_layer(DrNativeCpu *cpu,u8 *mem) {
    scope_close(cpu);
    const u32 layer=WORD(cpu->gpr[3]+LAYER_TASK_ID),mode=WORD(VIEW_MODE);
    view.radar=layer==LAYER_RADAR && mode!=2u && mode!=3u && WORD(SUBCAMERA_FOV)==RADAR_FOV_BITS;
    const float ratio=pixel_aspect();
    if (view.radar && ratio>1.f) scope_open(cpu,SCOPE_RADAR,ratio,1.f);
    mmx_extents(cpu,mem);
}

/* GXSetProjection(mtx r3, type r4). */
void mmx_projection(DrNativeCpu *cpu,u8 *mem) {
    (void)mem;
    if (view.scope==SCOPE_RADAR || view.task_open) return;
    if (cpu->gpr[4]!=GX_ORTHOGRAPHIC) {
        if (view.scope==SCOPE_CENTER) scope_close(cpu);
        return;
    }
    if (view.scope!=SCOPE_NONE) return;
    const float ratio=pixel_aspect();
    if (ratio>1.f) scope_open(cpu,SCOPE_CENTER,ratio,0.f);
}

/* Anchored modules: entry pushes the anchor for the tasks they queue, every
 * exit pops it. */
void mmx_context_begin(unsigned anchor) {
    if (view.context_depth<CONTEXT_DEPTH) view.context[view.context_depth]=(u8)anchor;
    ++view.context_depth;
}

void mmx_context_end(void) {
    if (view.context_depth) --view.context_depth;
}

/* 80011F80 entry: the task about to be handed out takes the current anchor. */
void mmx_task_allocate(DrNativeCpu *cpu,u8 *mem) {
    const int16_t next=(int16_t)dr_native_memory_read(cpu,mem,TASK_NEXT_INDEX,2,true,cpu->work);
    const u32 index=next<0 ? 0u : next>=(int16_t)TASK_COUNT ? TASK_COUNT-1u : (u32)next;
    const u32 depth=view.context_depth;
    view.task_anchor[index]=(u8)(depth && depth<=CONTEXT_DEPTH ? view.context[depth-1u] : ANCHOR_NONE);
}

/* A solid box spanning the whole EFB width (fades, cutscene bars) fills
 * the window. */
static bool full_width_box(DrNativeCpu *cpu,u8 *mem,u32 task) {
    if (WORD(task+TASK_FUNCTION)!=TASK_BOX) return false;
    const int16_t x1=(int16_t)dr_native_memory_read(cpu,mem,task+BOX_X1,2,true,cpu->work);
    const int16_t x2=(int16_t)dr_native_memory_read(cpu,mem,task+BOX_X2,2,true,cpu->work);
    return x1<=0 && x2>=(int16_t)MMX_SCANOUT_W;
}

/* The dialogue backdrop is a camera-facing black strip under the widened
 * perspective. Its queueing module also submits the NPC, and other scenes
 * use this same draw function for world geometry. Match only the backdrop. */
static bool dialogue_dim(DrNativeCpu *cpu,u8 *mem,u32 task) {
    if (WORD(task+TASK_FUNCTION)!=TASK_QUAD ||
        dr_native_memory_read(cpu,mem,task+QUAD_MODE,2,true,cpu->work)!=1u) return false;
    const u32 vertices=WORD(task+QUAD_VERTICES);
    if (vertices<0x80000000u || vertices>0x81800000u-4u*VERTEX_SIZE || (vertices&3u)) return false;
    if (WORD(vertices+0xCu)!=0x0000007Fu) return false;
    for (u32 i=0;i<4u;++i) {
        const u32 v=vertices+i*VERTEX_SIZE;
        if (WORD(v)!=bits_of((i&1u) ? 2000.f : -2000.f) ||
            WORD(v+4u)!=bits_of((i&2u) ? 2000.f : -2000.f) ||
            WORD(v+8u)!=bits_of(0.f)) return false;
    }
    return true;
}

/* Executor, before task->func(task). */
void mmx_task_begin(DrNativeCpu *cpu,u8 *mem,u32 task) {
    if (view.task_open || task<TASK_POOL || task>=TASK_POOL+TASK_SIZE*TASK_COUNT) return;
    const float ratio=pixel_aspect();
    if (ratio<=1.f) return;
    const u8 anchor=view.task_anchor[(task-TASK_POOL)/TASK_SIZE];
    if (dialogue_dim(cpu,mem,task)) {
        /* Cancel the frustum expansion for this strip until mmx_task_end. */
        view.task_token=dr_native_ui_view_begin(cpu,1.f/ratio,0.f);
    } else if (anchor==ANCHOR_FILL || full_width_box(cpu,mem,task)) {
        view.task_token=dr_native_ui_view_begin(cpu,1.f,0.f);
    } else {
        if (anchor==ANCHOR_NONE) return;
        view.task_token=dr_native_ui_view_begin(cpu,ratio,anchor==ANCHOR_LEFT ? -1.f : 1.f);
    }
    view.task_open=true;
}

/* Executor, after the call (and on its skip path). */
void mmx_task_end(DrNativeCpu *cpu) {
    if (!view.task_open) return;
    view.task_open=false;
    dr_native_ui_view_end(cpu,view.task_token);
}

/* Executor exit: the pool is reset for the next frame. */
void mmx_tasks_done(void) {
    memset(view.task_anchor,0,sizeof view.task_anchor);
}
