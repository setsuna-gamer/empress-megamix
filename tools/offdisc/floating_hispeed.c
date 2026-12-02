/* Floating hi-speed moved to ReMOD DETAIL OPTION. These boundaries are also used
 * by BPM notice and the preview editor, so the hooks stay as pass-throughs. */
#include "menu_settings.h"
extern struct mm_control menu_control;
extern unsigned long long fhs_restore_body(FS_ARGS),fhs_commit_body(FS_ARGS),fhs_speed_body(FS_ARGS),fhs_cover_body(FS_ARGS),fhs_index_body(FS_ARGS),fhs_index_set_body(FS_ARGS),fhs_ab_body(FS_ARGS),fhs_ab_set_body(FS_ARGS),fhs_velocity_body(FS_ARGS),fhs_ring_body(FS_ARGS);
extern unsigned long long fhs_hud0_body(FS_ARGS),fhs_hud1_body(FS_ARGS),fhs_hud2_body(FS_ARGS),fhs_hud3_body(FS_ARGS),fhs_hud4_body(FS_ARGS),fhs_hud5_body(FS_ARGS);
extern unsigned long long fhs_chart_body(FS_ARGS),fhs_prime_body(FS_ARGS);
static struct {u32 live,dirty;} fhs;
#ifdef PLAY_PREVIEW_ACTIVE
#define FHS_PREVIEW_GUARD if(PLAY_PREVIEW_ACTIVE())return 0;
#else
#define FHS_PREVIEW_GUARD
#endif
unsigned long long fhs_restore_call(FS_ARGS)
{
#ifdef PLAY_LIFT
 lift_prepare();
#endif
 FHS_PREVIEW_GUARD
 return fhs_restore_body(FS_PASS);
}
unsigned long long fhs_commit_call(FS_ARGS){FHS_PREVIEW_GUARD return fhs_commit_body(FS_PASS);}
unsigned long long fhs_chart_call(FS_ARGS){unsigned long long r=fhs_chart_body(FS_PASS);bn_start();return r;}
unsigned long long fhs_prime_call(FS_ARGS){unsigned long long r=fhs_prime_body(FS_PASS);bn_start();return r;}
#define FHS_PASS(name) unsigned long long name##_call(FS_ARGS){return name##_body(FS_PASS);}
FHS_PASS(fhs_ab)
FHS_PASS(fhs_ab_set)
FHS_PASS(fhs_index)
FHS_PASS(fhs_index_set)
FHS_PASS(fhs_speed)
FHS_PASS(fhs_cover)
FHS_PASS(fhs_velocity)
FHS_PASS(fhs_ring)
FHS_PASS(fhs_hud0)
FHS_PASS(fhs_hud1)
FHS_PASS(fhs_hud2)
FHS_PASS(fhs_hud3)
FHS_PASS(fhs_hud4)
FHS_PASS(fhs_hud5)
unsigned long long fhs_gn_text(FS_ARGS,unsigned long long ninth,unsigned long long unused){(void)unused;return fs_native_small_text(FS_PASS,ninth);}
unsigned long long fhs_label_text(FS_ARGS,unsigned long long ninth,unsigned long long unused){(void)unused;return fs_native_small_text(FS_PASS,ninth);}
static u32 fh_wait_field(void){return 0;}
unsigned long long fhs_bar_index(FS_ARGS){return fhs_index_body(FS_PASS);}
