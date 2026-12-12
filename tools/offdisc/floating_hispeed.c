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
/* ReMOD FLOATING HI-SPEED: one cover (SUDDEN+/HIDDEN+) position for every
 * song, like the green number. The native store is per song and only for
 * song ids 0..98 (0x19b530 / 0x19b620), so added songs always restarted at
 * the default. The position lives in launcher.cfg fhsc1..4 (SP 1P/2P, DP
 * left/right; saved at the next music select through fhs.dirty). The native
 * per-song store still runs and is used again when FHS is off. */
#define FHC_COVER(s) (*(volatile short *)(unsigned long)(0x2b4bf0u-0x7690+2*(s)))
static u32 fhc_on(u32 s){return remod_state[1] && *(volatile s32 *)(unsigned long)(0xf7f00+4*s)!=0;}
static u32 fhc_profile(u32 s){return (fs_dp()?2:0)+s;}
/* FHS settings (shared cover position, ReMOD's green number) keep what was
 * set before the song started: changes during play (phase 5 and later) are
 * used for that play only. fht_frame marks every play frame. */
static u32 fhp_live,fhp_stamp;
static void fhp_mark(u32 phase){fhp_live=phase>=5;fhp_stamp=fs_frame();}
static u32 fhp_playing(void){return fhp_live && (u32)(fs_frame()-fhp_stamp)<4;}
/* ReMOD stores its green number (0xf4384 -> native 0x19b450, one per style
 * and side) on every change and reloads it at the start of each play. */
#define fhg_native(a,b,c,d) (((void (*)(u32,s32,s32,s32))0x19b450)((a),(b),(c),(d)))
void fhg_store(u32 save,s32 style,s32 side,s32 value)
{
 if(fhp_playing())return;
 fhg_native(save,style,side,value);
}
static void fhc_store(u32 p,s32 v)
{
 u32 h=v<0?0:v>320?320:(u32)v;
 if(menu_control.options.cover[p]!=h){menu_control.options.cover[p]=h;fhs.dirty=1;}
}
unsigned long long fhs_restore_call(FS_ARGS)
{
#ifdef PLAY_LIFT
 lift_prepare();
#endif
 FHS_PREVIEW_GUARD
 unsigned long long r=fhs_restore_body(FS_PASS);
 for(u32 s=0;s<2;s++){
  if(!fhc_on(s)){LOOP_PAD();continue;}
  u32 p=fhc_profile(s);
  if(menu_control.options.cover[p]<=320)FHC_COVER(s)=(short)menu_control.options.cover[p];
  else fhc_store(p,FHC_COVER(s));
  LOOP_PAD();
 }
 return r;
}
unsigned long long fhs_commit_call(FS_ARGS)
{
 FHS_PREVIEW_GUARD
 if((u32)a<2 && fhc_on((u32)a) && !fhp_playing())fhc_store(fhc_profile((u32)a),FHC_COVER((u32)a));
 return fhs_commit_body(FS_PASS);
}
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
/* FHS adjustment target for ReMOD FLOATING HI-SPEED. With SUDDEN+/HIDDEN+
 * shown, START+turntable natively moves the cover; with ReMOD LIFT and no
 * cover it moves the lift. ReMOD then keeps the green number by changing the
 * hi-speed. SELECT during play switches that side to green-number mode:
 * START+turntable then changes ReMOD's hi-speed (cover and lift stay), at the
 * rate a cover move would change the visible length. ReMOD state
 * per side: 0xf7f00 FHS on, 0xf7f08 hi-speed, 0xf7fc0 LIFT setup active,
 * 0xfa1f0 LIFT on, 0xfa7f0 LIFT height. */
#ifndef FHS_TARGET_TEST
#define fht_word(a) (*(volatile s32 *)(unsigned long)(a))
#define fht_byte(a) (*(volatile u8 *)(unsigned long)(a))
#define fht_half(a) (*(volatile short *)(unsigned long)(a))
#define fht_tt_down_native(s) (((u32 (*)(u32))0x1306d0)(s))
#define fht_tt_up_native(s) (((u32 (*)(u32))0x130710)(s))
#define fht_apply(s) (((void (*)(u32))0xf4508)(s))
#define fht_visible(s) (((s32 (*)(u32))0xf40b4)(s))
#endif
#define FHT_GP 0x2b4bf0u
#define fht_on(s) (fht_word(0xf7f00+4*(s))!=0)
#define fht_hs(s) fht_word(0xf7f08+4*(s))
#define fht_lift_adjust(s) (fht_word(0xf7fc0+4*(s))!=0)
#define fht_lift_on(s) (fht_word(0xfa1f0+4*(s))!=0)
#define fht_lift(s) fht_word(0xfa7f0+4*(s))
#define fht_cover(s) (fht_byte(FHT_GP-0x768c+(s))!=0)
#define fht_cover_y(s) fht_half(FHT_GP-0x7690+2*(s))
#define fht_start(s) (fht_byte(FHT_GP-0x76a8+(s))!=0)
/* native cover options per side: +0 HIDDEN type, +4 SUDDEN type (2 = "+") */
#define fht_hidden_plus(s) (fht_word(0x7a32ac+(s)*0x2c)==2)
#define fht_pad(s) (*(volatile u16 *)(unsigned long)(0x724c8a+(s)*0x1c0))
#define FHT_SELECT 0x100u
#define FHT_START 0x800u
#define FHT_LANE 320
#define FHT_TOP 16
static struct {u32 green,select;} fht;
static u32 fht_active(u32 s)
{
    return remod_state[1] && fht_on(s) && (fht_cover(s) || fht_lift_on(s));
}
/* Green-number mode and START held: the native cover adjustment and ReMOD's
 * LIFT adjustment see no turntable movement. */
static u32 fht_hold(u32 s)
{
    return (fht.green&(1u<<s)) && fht_active(s) && fht_start(s) && !fht_lift_adjust(s);
}
/* The native START-held update (0x1f4ca8) skips a side while its SELECT is
 * held, which clears the START flag and hides ReMOD's white/green numbers.
 * Keep START held through the SELECT toggle while the switch is usable. */
#ifndef FHS_TARGET_TEST
#define fht_select_native(s) (((u32 (*)(u32))0x13ad30)(s))
#endif
u32 fht_select_skip(u32 s)
{
    if(fht_active(s) && (fht_pad(s)&FHT_START))return 0;
    return fht_select_native(s);
}
u32 fht_tt_down(u32 s){return fht_hold(s)?0:fht_tt_down_native(s);}
u32 fht_tt_up(u32 s){return fht_hold(s)?0:fht_tt_up_native(s);}
/* Called once per play frame before the native update. */
static void fht_frame(u32 phase)
{
    fhp_mark(phase);
    if(phase<3 || phase>5)return;
    u32 dp=fs_dp()!=0;
    for(u32 s=0;s<2;s++){
        u32 bit=1u<<s,sel=fht_pad(s)&FHT_SELECT,edge=sel && !(fht.select&bit);
        fht.select=(fht.select&~bit)|(sel?bit:0);
        if(!fht_active(s)){LOOP_PAD();continue;}
        if(edge){fht.green^=dp?3u:bit;}
        if(!fht_hold(s)){LOOP_PAD();continue;}
        s32 d=(s32)fht_tt_up_native(s)-(s32)fht_tt_down_native(s);
        if(!d){LOOP_PAD();continue;}
        /* Same feel as moving the cover: the green number changes as much as
         * a cover move of d lane pixels would change the visible length L
         * (green ~ L/hs), every frame without repeat delay. */
        s32 hs=fht_hs(s),len=fht_visible(s);
        if(len<16)len=16;
        s32 delta=hs*d/len;
        if(!delta)delta=d>0?1:-1;
        hs+=delta;
        if(hs<500)hs=500;if(hs>10000)hs=10000;
        fht_hs(s)=hs;if(dp)fht_hs(s^1)=hs;
        fht_apply(s);if(dp)fht_apply(s^1);
        LOOP_PAD();
    }
}
/* Mode label on the adjusted cover while START is held (lane y 0..320 from
 * the lane top; ReMOD draws the white/green numbers at the cover's edge, so
 * the label sits on the far side of those numbers). */
static void fht_draw(void)
{
    u32 hud=fs_word(0x2ad5e8),phase=fs_phase();
    if(!hud || phase<3 || phase>5 || !fs_font_ready())return;
    for(u32 s=0;s<2;s++){
        if(!fht_active(s) || !fht_start(s)){LOOP_PAD();continue;}
        u32 green=(fht.green&(1u<<s))!=0;
        s32 y,lift=fht_lift(s),bottom=FHT_LANE-lift;u32 step=10;
        const char *t;
        /* SUDDEN+: above the numbers; a thin cover gets the narrow font, kept
         * below the first visible lane line (about y=16). */
        if(fht_cover(s) && !fht_hidden_plus(s)){
            y=fht_cover_y(s)-27;
            if(y<FHT_TOP){step=7;y=FHT_TOP;}
            t="SHUTTER";
        }
        else if(fht_cover(s)){y=fht_cover_y(s)+19;if(y>bottom-12)y=bottom-12;t="SHUTTER";}
        else {y=bottom+20;t="LIFT";}
        if(green)t="GREEN";
        char text[16]="TT: ";s32 n=4;
        while(*t && n<15){text[n++]=*t++;LOOP_PAD();}text[n]=0;
        s32 x=(s32)fs_word(hud+0x104+s*4)+97-n*(s32)step/2;
        fs_text_sized(text,green?1:4,x,y,100,step,0,2,0,0);
        LOOP_PAD();
    }
}
