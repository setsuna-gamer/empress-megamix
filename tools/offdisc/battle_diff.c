/* 2P BATTLE split-difficulty support, always on (FREE / STANDARD music select).
 * 1P and 2P independently press SELECT to choose NORMAL / HYPER / ANOTHER / BLACK
 * with native DECIDE? rings/labels; both play standard SP charts (0x1e4170(song,0,diff)).
 * Difficulties whose BGM stream or WVB keysound bank differ cannot be mixed. Where
 * 2P has nothing else to choose, either SELECT moves both cursors together. */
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
#define BD_UNSET 5u
#define BD_KIND_STANDARD 1u
#define BD_NO_SONG 0x7fff /* added songs have negative ids */
static u32 bd_want = BD_UNSET; /* 2P's own choice, kept while scrolling over linked songs */
static u32 bd_p2_diff;         /* effective here: 0=NORMAL, 1=HYPER, 2=ANOTHER, 4=BLACK */
static u32 bd_follow, bd_follow_from; /* linked press pending: frames left, 1P's old difficulty */
static s32 bd_song;            /* last row: the next chart must be it, or come from RANDOM */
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

/* A selectable SP chart: the same native tests as the game's own SELECT. A file
 * id alone is not enough (5.1.1. has a HYPER file but no HYPER chart). */
static u8 *bd_ctx; /* Music Select list context (STANDARD stage limits); 0 outside that screen */
static u32 bd_has_chart(s32 song, u32 diff)
{
    return (!bd_ctx || chart_listed(bd_ctx, song, (s32)diff)) &&
           ((u32 (*)(s32, u32, u32))0x1e3dc0)(song, 0, diff) &&
           ((u32 (*)(s32, u32, u32))0x1e3b90)(song, 0, diff) &&
           ((u32 (*)(s32, u32, u32))0x1e4170)(song, 0, diff);
}

/* Check if (song, diff1, diff2) is eligible for 2P BATTLE split-difficulty:
 * both SP charts (dp=0) must exist and be distinct, and both must share the
 * exact same BGM stream fid and WVB keysound bank fid. */
static int bd_eligible(s32 song, u32 diff1, u32 diff2, u32 *lba2_out, u32 *bytes2_out)
{
    if (diff2 > 4u || diff2 == 3u || diff2 == diff1 || !bd_has_chart(song, diff2)) return 0;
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

/* Courses / training load charts without this screen: never split those. */
static u32 bd_kind(void) { u32 k = ((u32 (*)(void))0x1f5830)(); return k == 4u || k == BD_KIND_STANDARD; }

static int bd_is_ms_battle(void)
{
    if (fs_dp()) return 0;
    void *ctx = ((void *(*)(void))0x1686f0)();
    if (!ctx) return 0;
    return ((u32 (*)(void *))0x1959a0)(ctx) == 5u; /* 4 = 2 PLAYERS: one DP chart */
}

static int bd_active(void)
{
    /* MS mode 0 has no difficulty choice at all. */
    return MS_STATE && *(u32 *)(MS_STATE + 0x38) != 0u && bd_is_ms_battle();
}

static s32 bd_ms_song(void)
{
    if (I32(MS_STATE + 0x3c) != 3) return BD_NO_SONG;
    s32 cur = I32(MS_STATE + 0x28);
    return song_catalog_row(cur) >= 0 ? cur : BD_NO_SONG;
}

static u8 bd_chart_bits(s32 song)
{
    u8 bits = 0;
    for (u32 r = 0; r < 4u; r++) {
        if (bd_has_chart(song, sf_ranked[r])) bits |= (u8)(1u << sf_ranked[r]);
        LOOP_PAD();
    }
    return bits;
}

/* 2P's difficulty for this song: its own choice (closest existing chart) when it
 * can be mixed with 1P's, otherwise 1P's. */
static u32 bd_resolve(s32 song, u32 d1)
{
    u32 lba = 0, bytes = 0;
    s32 d = bd_want == BD_UNSET ? -1 : sf_fallback_diff(bd_chart_bits(song), (s32)bd_want);
    return d >= 0 && bd_eligible(song, d1, (u32)d, &lba, &bytes) ? (u32)d : d1;
}

/* Once per Music Select frame, before drawing. */
static void bd_sync(u8 *scene)
{
    bd_ctx = scene && I32(scene + 0x2c) == 3 ? (u8 *)(unsigned long)(u32)I32(scene + 0xd4) : 0;
    if (!bd_active()) { bd_want = BD_UNSET; bd_follow = 0; return; }
    u32 d1 = bd_ms_p1_diff();
    s32 sid = bd_ms_song();
    if (d1 == 3u) d1 = 0u;
    if (bd_want == BD_UNSET) bd_want = d1;
    if (bd_follow) {
        bd_follow--;
        if (d1 != bd_follow_from) { bd_want = d1; bd_follow = 0; }
    }
    /* Deciding a song leaves phases 1 (folders) / 3 (songs): keep what was on screen. */
    u32 phase = I32(MS_STATE + 0x3c);
    if (phase != 1u && phase != 3u) return;
    bd_p2_diff = sid != BD_NO_SONG ? bd_resolve(sid, d1) : bd_want;
    bd_song = sid;
}

/* Next difficulty 2P can select beside 1P's; BD_UNSET = none, the cursors are linked. */
static u32 bd_next_p2_diff(u32 d1)
{
    s32 sid = bd_ms_song();
    u32 slot = bd_diff_to_slot(bd_p2_diff);
    for (u32 step = 1; step <= 3u; step++) {
        u32 d = bd_slot_to_diff((slot + step) & 3u), lba = 0, bytes = 0;
        if (sid == BD_NO_SONG || d == d1 || bd_eligible(sid, d1, d, &lba, &bytes)) {
            if (d != bd_p2_diff) return d;
        }
        LOOP_PAD();
    }
    return BD_UNSET;
}

/* Hook at Music Select difficulty-change jal 0x130350 (FREE) / 0x130010 (STANDARD) sites: 1P SELECT is native;
 * 2P SELECT moves 2P alone (native SE). Linked: either press moves both natively. */
unsigned long long bd_select_btn(FS_ARGS)
{
    (void)a; (void)b; (void)c; (void)d;
    /* While an option panel is open (0x7a97d8+4i: 1 = closed), SELECT switches the option
     * screen / DETAIL OPTION only: never the difficulty (and so the play data) behind it. */
    if (*(volatile u32 *)0x7a97d8u > 1u || *(volatile u32 *)0x7a97dcu > 1u) return 0;
    if (!bd_active()) return MS_STATE && *(u32 *)(MS_STATE + 0x38) == 1u ? ((u32 (*)(void))0x130010)() : ((u32 (*)(void))0x130350)();
    u32 p1 = ((u32 (*)(u32))0x13ad60)(0u) & 0xffu;
    u32 p2 = ((u32 (*)(u32))0x13ad60)(1u) & 0xffu;
    if (!p1 && !p2) return 0;
    u32 d1 = bd_ms_p1_diff(), next = bd_next_p2_diff(d1);
    if (next == BD_UNSET) {
        bd_follow = 60u;
        bd_follow_from = d1;
        return 1u;
    }
    if (p2) {
        bd_want = bd_p2_diff = next;
        bd_follow = 0;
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
    if (!params || !bd_active()) return r;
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
    if (bd_want != BD_UNSET && bd_kind() && !PLAY_PREVIEW_ACTIVE() &&
        ((u32 (*)(void))0x205d40)() && !((u32 (*)(void))0x205d50)()) {
        s32 song = ((s32 (*)(void))0x205e00)();
        u32 diff1 = ((u32 (*)(void))0x205de0)();
        bd_ctx = 0; /* freed with the screen; its choice was already resolved there */
        /* RANDOM SELECT: the real song is known only here. STANDARD's stage limit can
         * no longer be checked then, so both sides keep 1P's chart. */
        u32 diff2 = bd_song != BD_NO_SONG ? bd_p2_diff : ((u32 (*)(void))0x1f5830)() == 4u ? bd_resolve(song, diff1) : diff1;
        u32 lba2 = 0, bytes2 = 0;
        if ((bd_song == BD_NO_SONG || (u8)bd_song == (u8)song) && bd_eligible(song, diff1, diff2, &lba2, &bytes2)) {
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
