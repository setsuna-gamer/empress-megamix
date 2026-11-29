/* 2P BATTLE split-difficulty support.
 * MOD MENU -> GAME OPTIONS -> SPLIT BATTLE DIFF toggles this feature ON/OFF.
 * When ON in 2P BATTLE, 1P and 2P independently press SELECT on Music Select
 * to choose NORMAL / HYPER / ANOTHER / BLACK with native DECIDE? rings/labels.
 * Both players play standard SP charts (0x1e4170(song, 0, diff)).
 * Songs whose BGM stream or WVB keysound bank differs between the two chosen
 * difficulties are excluded and automatically fall back to same difficulty. */
#ifndef BATTLE_DIFF_TEST
extern s32 vd_pread(u32 lba, u32 off, u32 n, void *buf);
extern unsigned long long bd_mode_flags_body(FS_ARGS), bd_pacemaker_body(FS_ARGS);
extern unsigned long long bd_decide_draw_body(FS_ARGS);
extern void bd_clear_battle_mirror(void);
extern u8 *bd_pacemaker_obj(void);
static void bd_draw_decide(u8 *scene);
#endif

/* EMPRESS native difficulty indices (verified from 0x25d550 & 0x1e4170):
 * 0=NORMAL, 1=HYPER, 2=ANOTHER, 3=BEGINNER, 4=BLACK ANOTHER.
 * Music Select slots: 0=NORMAL, 1=HYPER, 2=ANOTHER, 3=BLACK. */
static u32 bd_enabled;
static u32 bd_p2_diff; /* 0=NORMAL, 1=HYPER, 2=ANOTHER, 4=BLACK */
static u32 bd_live;

static u32 bd_diff_to_slot(u32 diff)
{
    if (diff <= 2u) return diff;
    if (diff == 4u) return 3u;
    return 0u;
}

static u32 bd_slot_to_diff(u32 slot)
{
    if (slot <= 2u) return slot;
    if (slot == 3u) return 4u;
    return 0u;
}

/* Map EMPRESS native difficulty (0=N, 1=H, 2=A, 4=B) to the 3 hexagon columns (0..2). */
static u32 bd_hex_col(u32 diff)
{
    if (diff == 0u) return 0u;
    if (diff == 1u) return 1u;
    return 2u;
}

/* Merge P1 SP event stream (e1) and P2 SP event stream (e2) into out.
 * Each event is 2 u32 words: {time, w1}, type = w1 & 0xf.
 * Returns merged event count (including terminating type 6), or 0 on overflow/error. */
static u32 bd_merge_charts(const u32 *e1, u32 max1, const u32 *e2, u32 max2, u32 *out, u32 max_out)
{
    u32 i1 = 0, i2 = 0, n = 0;
    u32 end1 = 0, end2 = 0, end1_t = 0, end2_t = 0, end1_w1 = 6;
    while (!end1 || !end2) {
        u32 t1 = 0xffffffffu, w1 = 0, ty1 = 0;
        u32 t2 = 0xffffffffu, w2 = 0, ty2 = 0;
        while (!end1) {
            if (i1 >= max1) return 0;
            t1 = e1[i1 * 2];
            w1 = e1[i1 * 2 + 1];
            ty1 = w1 & 0xfu;
            if (ty1 == 6u) {
                end1 = 1;
                end1_t = t1;
                end1_w1 = w1;
                break;
            }
            if (ty1 == 1u || ty1 == 3u) {
                i1++;
                LOOP_PAD();
                continue;
            }
            break;
        }
        while (!end2) {
            if (i2 >= max2) return 0;
            t2 = e2[i2 * 2];
            w2 = e2[i2 * 2 + 1];
            ty2 = w2 & 0xfu;
            if (ty2 == 6u) {
                end2 = 1;
                end2_t = t2;
                break;
            }
            if (ty2 != 0u && ty2 != 2u && ty2 != 0xcu) {
                i2++;
                LOOP_PAD();
                continue;
            }
            break;
        }
        if (end1 && end2) break;
        if (n + 1 >= max_out) return 0;
        if (!end1 && (end2 || t1 <= t2)) {
            out[n * 2] = t1;
            out[n * 2 + 1] = w1;
            n++;
            i1++;
        } else {
            u32 mapped = w2;
            if (ty2 == 0u) mapped = (w2 & ~0xfu) | 1u;
            else if (ty2 == 2u) mapped = (w2 & ~0xfu) | 3u;
            else if (ty2 == 0xcu) mapped = w2 ^ 0x10u;
            out[n * 2] = t2;
            out[n * 2 + 1] = mapped;
            n++;
            i2++;
        }
        LOOP_PAD();
    }
    if (n >= max_out) return 0;
    out[n * 2] = end1_t >= end2_t ? end1_t : end2_t;
    out[n * 2 + 1] = end1_w1;
    return n + 1;
}

#ifndef BATTLE_DIFF_TEST
#define BD_CHART_MAX_BYTES 0x20000u
#define BD_CHART_RAW_MAX   0x10000u

static u32 bd_ms_p1_slot(void)
{
    if (!MS_STATE) return 0u;
    u32 slot = *(u32 *)(MS_STATE + 0x20);
    return slot <= 3u ? slot : 0u;
}

static u32 bd_ms_p1_diff(void)
{
    if (!MS_STATE) return 0u;
    u32 mode = *(u32 *)(MS_STATE + 0x38);
    u32 slot = *(u32 *)(MS_STATE + 0x20);
    if (mode > 2u || slot > 4u) return 0u;
    u32 d = *(const u32 *)(unsigned long)(0x25d550u + (mode * 5u + slot) * 4u);
    if (d == 6u) return 0u;
    return d <= 4u ? d : 0u;
}

static int bd_fid_extent(u32 fid, u32 *lba_out, u32 *bytes_out)
{
    const u32 *e;
    u32 base;
    if (!fid) return 0;
    if (fid < 1062u) {
        e = (const u32 *)(unsigned long)(0x23c2f0u + fid * 12u);
        u32 idx = fid < 0x38u ? 0u : (fid < 0x39eu ? 1u : 2u);
        base = ((const u32 *)0x78aee4u)[idx];
    } else {
        if (!sdb.fid_tab) return 0;
        e = sdb.fid_tab + (fid - 1062u) * 3u;
        base = ((const u32 *)0x78aee4u)[2];
    }
    if (!e[2] || e[2] > BD_CHART_RAW_MAX) return 0;
    *lba_out = base + e[0];
    *bytes_out = e[2];
    return 1;
}

/* Check if (song, diff1, diff2) is eligible for 2P BATTLE split-difficulty:
 * both SP charts (dp=0) must exist and be distinct, and both must share the
 * exact same BGM stream fid and WVB keysound bank fid. */
static int bd_eligible(s32 song, u32 diff1, u32 diff2, u32 *lba2_out, u32 *bytes2_out)
{
    if (diff2 > 4u || diff2 == 3u || diff2 == diff1) return 0;
    u32 fid1 = ((u32 (*)(s32, u32, u32))0x1e4170)(song, 0, diff1);
    u32 fid2 = ((u32 (*)(s32, u32, u32))0x1e4170)(song, 0, diff2);
    if (!fid1 || !fid2 || fid1 == fid2) return 0;
    /* Exclude songs whose audio (BGM stream or WVB keysound bank) differs by difficulty. */
    u32 bgm1 = ((u32 (*)(s32, u32, u32))0x1e3f30)(song, 0, diff1);
    u32 bgm2 = ((u32 (*)(s32, u32, u32))0x1e3f30)(song, 0, diff2);
    if (bgm1 != bgm2) return 0;
    u32 wvb1 = ((u32 (*)(s32, u32, u32))0x1e4050)(song, 0, diff1);
    u32 wvb2 = ((u32 (*)(s32, u32, u32))0x1e4050)(song, 0, diff2);
    if (wvb1 != wvb2) return 0;
    return bd_fid_extent(fid2, lba2_out, bytes2_out);
}

/* Cycle P2's SP difficulty (0=N, 1=H, 2=A, 4=B) on P2 SELECT press in Music Select. */
static void bd_cycle_p2_diff(void)
{
    u32 cur_slot = bd_diff_to_slot(bd_p2_diff);
    s32 sid = -1;
    if (MS_STATE && I32(MS_STATE + 0x3c) == 3) {
        s32 cur = I32(MS_STATE + 0x28);
        if (song_catalog_row(cur) >= 0) sid = cur;
    }
    if (sid >= 0) {
        for (u32 step = 1; step <= 4; step++) {
            u32 cand_slot = (cur_slot + step) & 3u;
            u32 cand_diff = bd_slot_to_diff(cand_slot);
            if (((u32 (*)(s32, u32, u32))0x1e4170)(sid, 0, cand_diff)) {
                bd_p2_diff = cand_diff;
                return;
            }
            LOOP_PAD();
        }
    } else {
        bd_p2_diff = bd_slot_to_diff((cur_slot + 1u) & 3u);
    }
}

static int bd_is_ms_battle(void)
{
    if (fs_dp()) return 0;
    void *ctx = ((void *(*)(void))0x1686f0)();
    if (!ctx) return 0;
    return ((u32 (*)(void *))0x1959a0)(ctx) >= 4u;
}

/* Hook at Music Select difficulty-change jal 0x130350 sites:
 * split 1P SELECT (native) from 2P SELECT (cycles bd_p2_diff + native SE). */
unsigned long long bd_select_btn(FS_ARGS)
{
    (void)a; (void)b; (void)c; (void)d;
    if (!bd_enabled || !bd_is_ms_battle()) {
        return ((u32 (*)(void))0x130350)();
    }
    u32 p1 = ((u32 (*)(u32))0x13ad60)(0u) & 0xffu;
    u32 p2 = ((u32 (*)(u32))0x13ad60)(1u) & 0xffu;
    if (p2) {
        bd_cycle_p2_diff();
        ((void (*)(u32))0x140260)(0x1000bu);
    }
    return p1;
}

/* Hook at 0x1942b0 (native glowing hexagon ring + DECIDE? sprite renderer):
 * after native 1P draw, draw the exact same native ring / DECIDE? sprite for P2
 * on P2's chosen difficulty slot whenever P2's slot differs from P1's slot. */
unsigned long long bd_decide_draw_call(FS_ARGS)
{
    u8 *params = (u8 *)(unsigned long)a;
    u32 pass = (u32)b;
    u32 base_x = params ? *(u32 *)(params + 0x08) : 0u;
    unsigned long long r = bd_decide_draw_body(FS_PASS);
    if (!params || !bd_enabled || !bd_is_ms_battle() || !MS_STATE)
        return r;
    if (*(u32 *)(MS_STATE + 0x38) == 0u) return r;
    u32 s1 = bd_ms_p1_slot();
    u32 s2 = bd_diff_to_slot(bd_p2_diff);
    if (s2 == s1) return r;
    u32 saved_x = *(u32 *)(params + 0x08);
    u32 saved_20 = *(u32 *)(params + 0x20);
    u32 saved_24 = *(u32 *)(params + 0x24);
    *(u32 *)(params + 0x08) = base_x + ((const u32 *)0x25d880u)[s2];
    if (pass == 1u) {
        *(u32 *)(params + 0x20) = 100u;
        *(u32 *)(params + 0x24) = 0u;
        ((void (*)(u32, u32, u8 *))0x12f9b0)(((const u32 *)0x25d870u)[s2], 2u, params);
    } else {
        *(u32 *)(params + 0x20) = 100u;
        *(u32 *)(params + 0x24) = 100u;
        ((void (*)(u32, u32, u8 *))0x12f9b0)(((const u32 *)0x25d860u)[s2], 2u, params);
        *(s32 *)(params + 0x20) = -100;
        *(u32 *)(params + 0x24) = 0u;
        ((void (*)(u32, u32, u8 *))0x12f9b0)(0x12f001fu, 2u, params);
    }
    *(u32 *)(params + 0x08) = saved_x;
    *(u32 *)(params + 0x20) = saved_20;
    *(u32 *)(params + 0x24) = saved_24;
    return r;
}

/* Hook at 0x13cdf0 (replaces jal 0x13cb50 inside chart load callback 0x13cd80).
 * gp[-0x7b2c] already points to chart_buf + 8. */
unsigned long long bd_chart_parse(FS_ARGS)
{
    (void)a; (void)b; (void)c; (void)d;
    bd_live = 0;
    if (bd_enabled && !PLAY_PREVIEW_ACTIVE() &&
        ((u32 (*)(void))0x205d40)() && !((u32 (*)(void))0x205d50)()) {
        s32 song = ((s32 (*)(void))0x205e00)();
        u32 diff1 = ((u32 (*)(void))0x205de0)();
        u32 diff2 = bd_p2_diff;
        u32 lba2 = 0, bytes2 = 0;
        if (bd_eligible(song, diff1, diff2, &lba2, &bytes2)) {
            u8 *raw2 = malloc_(bytes2);
            u8 *buf2 = malloc_(BD_CHART_MAX_BYTES);
            u8 *merged = malloc_(BD_CHART_MAX_BYTES);
            if (raw2 && buf2 && merged) {
                if ((u32)vd_pread(lba2, 0, bytes2, raw2) == bytes2) {
                    u8 key[16];
                    ((void (*)(u8 *))0x13d050)(key);
                    ((void (*)(void *, const u8 *, u32, u32))0x227210)((void *)0x726330, key, 16u, 0u);
                    ((void (*)(void *, void *, void *, u32))0x226ea0)((void *)0x726330, raw2, raw2, bytes2);
                    u8 *end2 = ((u8 *(*)(u32, const u8 *, u8 *))0x13cf50)(0u, raw2, buf2);
                    u32 dec2 = (u32)(end2 - buf2);
                    if (dec2 >= 16u && dec2 <= BD_CHART_MAX_BYTES) {
                        u8 *buf1 = ((u8 *(*)(void))0x13a660)();
                        u32 max_ev = (BD_CHART_MAX_BYTES - 8u) / 8u;
                        u32 max2 = (dec2 - 8u) / 8u;
                        u32 merged_n = bd_merge_charts(
                            (const u32 *)(buf1 + 8), max_ev,
                            (const u32 *)(buf2 + 8), max2,
                            (u32 *)merged, max_ev);
                        if (merged_n > 0) {
                            memcpy_(buf1 + 8, merged, (s32)(merged_n * 8u));
                            bd_live = 1;
                            /* 0x1ead00 runs during pre-load reset (0x1e5e80) BEFORE
                             * chart load completes, so clear the P1<->P2 mirror bit
                             * (gp[-0x77a4] bit 0x10) right here as well. */
                            bd_clear_battle_mirror();
                        }
                    }
                }
            }
            if (merged) free_(merged);
            if (buf2) free_(buf2);
            if (raw2) free_(raw2);
        }
    }
    ((void (*)(void))0x13cb50)();
    return 0;
}

/* Hook at 0x1ead00: clear battle P1->P2 mirror bit (0x10 in gp[-0x77a4]) when
 * split-difficulty is active so P1 and P2 spawn their own notes/keysounds. */
unsigned long long bd_mode_flags_call(FS_ARGS)
{
    unsigned long long r = bd_mode_flags_body(FS_PASS);
    if (bd_live) {
        if (((u32 (*)(void))0x205d40)() && !((u32 (*)(void))0x205d50)())
            bd_clear_battle_mirror();
        else
            bd_live = 0;
    }
    return r;
}

/* Hook at 0x1e69dc (replaces jal 0x205d40): keep P2's own note count in
 * gp[-0x778c] instead of overwriting it with P1's note count. */
unsigned long long bd_notes_linked(FS_ARGS)
{
    (void)a; (void)b; (void)c; (void)d;
    if (bd_live) return 0;
    return ((u32 (*)(void))0x205d40)();
}

/* Hook at 0x1e5040: set independent P1 and P2 total note counts on the
 * pacemaker/score-graph object (gp[-0x77e0]) when split-difficulty is active. */
unsigned long long bd_pacemaker_call(FS_ARGS)
{
    unsigned long long r = bd_pacemaker_body(FS_PASS);
    if (bd_live) {
        u8 *obj = bd_pacemaker_obj();
        if (obj) {
            *(u16 *)(obj + 0xe6) = (u16)((u32 (*)(u32))0x13c770)(0u);
            *(u16 *)(obj + 0x196) = (u16)((u32 (*)(u32))0x13c770)(1u);
        }
    }
    return r;
}
#endif
