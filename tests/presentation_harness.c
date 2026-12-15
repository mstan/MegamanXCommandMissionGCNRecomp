/* SPDX-License-Identifier: MIT */
/* Host-only pinning test for runtime/presentation.c (no game data).
 * Builds the guest words the hooks read in a synthetic MEM1, using the
 * GXRE08 addresses listed in runtime/HOOKMAP.md, and emulates the engine's
 * UI view stack (dr_native_ui_view_begin/end, including its LIFO check).
 *
 *   clang -std=c11 -Wall -Wextra -I<engine>/third_party/lle/recompiler/src \
 *         -I<engine>/include tests/presentation_harness.c -o harness
 */
#include <math.h>
#include "../runtime/presentation.c"
#include <stdio.h>
#include <stdlib.h>

/* ---- engine stand-ins ---------------------------------------------------- */
static u8 *ram;
static unsigned stores,failures;
static float aspect_now=1.f;
static u32 depth;
static float stack_s[64],stack_a[64],cur_s=1.f,cur_a=0.f;

static u32 off(u32 ea) { return ea-0x80000000u; }
static u32 rd(u32 ea,unsigned n) { u32 v=0; for (unsigned i=0;i<n;++i) v=v<<8|ram[off(ea)+i]; return v; }
static void wr(u32 ea,unsigned n,u32 v) { for (unsigned i=0;i<n;++i) ram[off(ea)+i]=(u8)(v>>(8*(n-1-i))); }

u32 dr_native_load8(DrNativeCpu *c,u32 ea,u64 w) { (void)c;(void)w; return rd(ea,1); }
u32 dr_native_load16(DrNativeCpu *c,u32 ea,u64 w) { (void)c;(void)w; return rd(ea,2); }
u32 dr_native_load32(DrNativeCpu *c,u32 ea,u64 w) { (void)c;(void)w; return rd(ea,4); }
void dr_native_store8(DrNativeCpu *c,u32 ea,u32 v,u64 w) { (void)c;(void)w; ++stores; wr(ea,1,v); }
void dr_native_store16(DrNativeCpu *c,u32 ea,u32 v,u64 w) { (void)c;(void)w; ++stores; wr(ea,2,v); }
void dr_native_store32(DrNativeCpu *c,u32 ea,u32 v,u64 w) { (void)c;(void)w; ++stores; wr(ea,4,v); }
u32 dr_native_read_observed(DrNativeCpu *c,u32 ea,unsigned b,u64 w) { (void)c;(void)ea;(void)b;(void)w; abort(); }
void dr_native_write_observed(DrNativeCpu *c,u32 ea,unsigned b,u32 v,u64 w) { (void)c;(void)ea;(void)b;(void)v;(void)w; abort(); }

float dr_native_ui_view_pixel_aspect(uint32_t w,uint32_t h) { (void)w;(void)h; return aspect_now; }
uint32_t dr_native_ui_view_begin(DrNativeCpu *c,float s,float a) {
    (void)c;
    if (s==1.f && !depth) return UINT32_MAX;
    if (!(s>0.f) || depth>=64u) { printf("FAIL begin s=%g depth=%u\n",s,depth); ++failures; return UINT32_MAX; }
    stack_s[depth]=cur_s;stack_a[depth]=cur_a;
    cur_s=1.f/s;cur_a=a;
    return depth++;
}
void dr_native_ui_view_end(DrNativeCpu *c,uint32_t t) {
    (void)c;
    if (t==UINT32_MAX) return;
    if (t+1u!=depth) { printf("FAIL end token=%u depth=%u\n",t,depth); ++failures; return; }
    --depth; cur_s=stack_s[t]; cur_a=stack_a[t];
}

/* ---- checks -------------------------------------------------------------- */
#define CHECK(cond,...) do { if (!(cond)) { printf("FAIL %s:%d ",__FILE__,__LINE__); printf(__VA_ARGS__); printf("\n"); ++failures; } } while (0)

static DrNativeCpu cpu;
static u8 *mem;
#define LAYER_TASK 0x80600000u
#define PROJECTION 0x80600100u

static float extent(unsigned i) { return float_of(rd(extent_address[i],4)); }
static void reset_extents(void) { for (unsigned i=0;i<4;++i) wr(extent_address[i],4,bits_of(extent_base[i])); }
static u32 task_at(u32 index) { return TASK_POOL+index*TASK_SIZE; }

static void layer(u32 id,u32 mode,u32 fov_bits) {
    wr(LAYER_TASK+LAYER_TASK_ID,4,id); wr(VIEW_MODE,4,mode); wr(SUBCAMERA_FOV,4,fov_bits);
    cpu.gpr[3]=LAYER_TASK; mmx_layer(&cpu,mem);
}
static void projection(u32 type) { cpu.gpr[3]=PROJECTION; cpu.gpr[4]=type; mmx_projection(&cpu,mem); }
static void allocate(u32 index) { wr(TASK_NEXT_INDEX,2,index); mmx_task_allocate(&cpu,mem); }
static void box_task(u32 index,int16_t x1,int16_t x2) {
    const u32 t=task_at(index);
    wr(t+TASK_FUNCTION,4,TASK_BOX); wr(t+BOX_X1,2,(u16)x1); wr(t+BOX_X2,2,(u16)x2);
}
static void sprite_task(u32 index) { wr(task_at(index)+TASK_FUNCTION,4,0x80034A88u); }

static void off_changes_nothing(void) {
    aspect_now=1.f; reset_extents(); stores=0;
    layer(0,0,0); projection(GX_ORTHOGRAPHIC); projection(0);
    mmx_context_begin(ANCHOR_RIGHT); allocate(3); mmx_context_end();
    sprite_task(3); mmx_task_begin(&cpu,mem,task_at(3)); mmx_task_end(&cpu); mmx_tasks_done();
    mmx_extents(&cpu,mem);
    CHECK(stores==0,"off: %u guest stores",stores);
    CHECK(depth==0,"off: depth %u",depth);
    for (unsigned i=0;i<4;++i) CHECK(extent(i)==extent_base[i],"off: extent %u = %g",i,extent(i));
}

static void widened_3d(float ratio) {
    aspect_now=ratio; reset_extents(); memset(&view,0,sizeof view);
    layer(0,0,0);
    for (unsigned i=0;i<4;++i) CHECK(extent(i)==extent_base[i]*ratio,"3d %g: extent %u = %g",ratio,i,extent(i));
    CHECK(depth==0,"3d: perspective layer opened a view");
    /* A foreign value is left alone. */
    wr(extent_address[0],4,bits_of(-33.f)); mmx_extents(&cpu,mem);
    CHECK(extent(0)==-33.f,"foreign extent overwritten: %g",extent(0));
    /* A stale widening (restored checkpoint) is rewritten at the current aspect. */
    wr(extent_address[1],4,bits_of(80.f*2.f)); mmx_extents(&cpu,mem);
    CHECK(extent(1)==80.f*ratio,"stale widening: %g",extent(1));
    /* Turning widescreen off restores the original framing. */
    aspect_now=1.f; mmx_extents(&cpu,mem);
    for (unsigned i=1;i<4;++i) CHECK(extent(i)==extent_base[i],"restore: extent %u = %g",i,extent(i));
}

static void radar_layer(void) {
    const float ratio=16.f/9.f/(640.f/448.f);
    aspect_now=ratio; reset_extents(); memset(&view,0,sizeof view);
    layer(LAYER_RADAR,0,RADAR_FOV_BITS);
    CHECK(depth==1 && cur_a==1.f && cur_s==1.f/ratio,"radar: depth %u anchor %g scale %g",depth,cur_a,cur_s);
    CHECK(extent(0)==-80.f && extent(1)==80.f,"radar: setter extents %g %g",extent(0),extent(1));
    CHECK(extent(2)==-80.f*ratio,"radar: layer extents %g",extent(2));
    projection(GX_ORTHOGRAPHIC);
    CHECK(depth==1,"radar: ortho opened a second view");
    /* Letterboxed cutscene camera on layer 11 is not the radar. */
    layer(LAYER_RADAR,2,RADAR_FOV_BITS);
    CHECK(depth==0 && !view.radar,"letterbox: radar view %u",depth);
    CHECK(extent(0)==-80.f*ratio,"letterbox: setter extents %g",extent(0));
    layer(1,0,0);
    CHECK(depth==0,"next layer left a view open");
}

static void centered_2d(void) {
    const float ratio=1.5f;
    aspect_now=ratio; reset_extents(); memset(&view,0,sizeof view);
    layer(5,0,0);
    projection(GX_ORTHOGRAPHIC);
    CHECK(depth==1 && cur_a==0.f && cur_s==1.f/ratio,"2d: depth %u anchor %g",depth,cur_a);
    projection(GX_ORTHOGRAPHIC);
    CHECK(depth==1,"2d: second ortho nested");
    projection(0);
    CHECK(depth==0,"2d: perspective left the view open");
    projection(GX_ORTHOGRAPHIC); layer(6,0,0);
    CHECK(depth==0,"2d: layer marker left the view open");
}

static void anchored_tasks(void) {
    const float ratio=16.f/9.f/(640.f/448.f);
    aspect_now=ratio; reset_extents(); memset(&view,0,sizeof view);
    /* Battle HUD: status left, turn bar right, a nested right module inside
     * a left one, an unanchored task, and a full-width box. */
    mmx_context_begin(ANCHOR_LEFT); allocate(0); allocate(1);
    mmx_context_begin(ANCHOR_RIGHT); allocate(2); mmx_context_end();
    allocate(3); mmx_context_end();
    allocate(4);
    mmx_context_begin(ANCHOR_RIGHT); allocate(5); mmx_context_end();
    allocate(6);
    for (u32 i=0;i<6;++i) sprite_task(i);
    box_task(6,0,640);
    box_task(4,100,300);
    layer(9,0,0); projection(GX_ORTHOGRAPHIC);
    const float want_anchor[7]={-1.f,-1.f,1.f,-1.f,0.f,1.f,0.f};
    const u32 want_depth[7]={2,2,2,2,1,2,2};
    for (u32 i=0;i<7;++i) {
        mmx_task_begin(&cpu,mem,task_at(i));
        CHECK(depth==want_depth[i],"task %u: depth %u",i,depth);
        if (i==6) CHECK(cur_s==1.f,"full box: scale %g",cur_s);
        else CHECK(cur_a==want_anchor[i],"task %u: anchor %g",i,cur_a);
        projection(GX_ORTHOGRAPHIC); /* a 2D task sets its own ortho */
        CHECK(depth==want_depth[i],"task %u: projection changed depth to %u",i,depth);
        mmx_task_end(&cpu);
        CHECK(depth==1,"task %u: end left depth %u",i,depth);
    }
    /* The battle-entry transition fills the window unscaled. */
    mmx_context_begin(ANCHOR_FILL); allocate(8); mmx_context_end();
    sprite_task(8); mmx_task_begin(&cpu,mem,task_at(8));
    CHECK(depth==2 && cur_s==1.f && cur_a==0.f,"fill: depth %u scale %g",depth,cur_s);
    mmx_task_end(&cpu);
    /* A pointer outside the pool is ignored. */
    mmx_task_begin(&cpu,mem,0x80001000u); CHECK(depth==1,"foreign task opened a view");
    mmx_task_end(&cpu);
    mmx_tasks_done();
    mmx_task_begin(&cpu,mem,task_at(0));
    CHECK(depth==1,"anchors survived the executor reset");
    mmx_task_end(&cpu);
    layer(10,0,0);
    CHECK(depth==0,"layer left depth %u",depth);
    /* Context overflow pops cleanly. */
    for (unsigned i=0;i<CONTEXT_DEPTH+3;++i) mmx_context_begin(ANCHOR_RIGHT);
    for (unsigned i=0;i<CONTEXT_DEPTH+3;++i) mmx_context_end();
    allocate(7); CHECK(view.task_anchor[7]==ANCHOR_NONE,"context overflow leaked an anchor");
    wr(TASK_NEXT_INDEX,2,0xFFFFu); mmx_task_allocate(&cpu,mem);
    wr(TASK_NEXT_INDEX,2,4000u); mmx_task_allocate(&cpu,mem);
}

int main(void) {
    ram=calloc(1,0x01800000u);
    if (!ram) return 2;
    mem=ram;
    off_changes_nothing();
    widened_3d(16.f/9.f/(640.f/448.f));
    widened_3d(21.f/9.f/(640.f/448.f));
    widened_3d(32.f/9.f/(640.f/448.f));
    radar_layer();
    centered_2d();
    anchored_tasks();
    off_changes_nothing();
    if (failures) { printf("%u failures\n",failures); return 1; }
    printf("presentation harness: ok\n");
    return 0;
}
