/* 1-song-per-row folder difficulty fallback (ported from progre/iidx-cs-archive).
 * When a selected difficulty (NORMAL/HYPER/ANOTHER/BLACK) has no chart for a
 * song, show the closest lower difficulty instead, or the closest higher
 * difficulty if none exists below. BEGINNER (diff 3) is excluded. */

static const u8 sf_ranked[4] = { 0, 1, 2, 4 };

/* Saved (category, difficulty_slot) of the currently open 1-song folder.
 * Used on folder close and post-play resume so hovering/playing a fallback
 * chart does not overwrite the folder's selected difficulty. */
u32 sf_saved[2] = { 0xffffffffu, 0u };

static s32 sf_diff_rank(s32 d)
{
    if (d == 0) return 0;
    if (d == 1) return 1;
    if (d == 2) return 2;
    if (d == 4) return 3;
    return -1;
}

/* Return the actual chart difficulty to show for a song with chart bitmask
 * `bits` (bit d = diff d exists) when folder difficulty `d` is selected,
 * or -1 if no chart should be shown. */
static s32 sf_fallback_diff(u8 bits, s32 d)
{
    s32 r = sf_diff_rank(d), i;
    if (r < 0) return (d >= 0 && d < 5 && (bits >> d & 1)) ? d : -1;
    for (i = r; i >= 0; i--) {
        if (bits >> sf_ranked[i] & 1) return sf_ranked[i];
        LOOP_PAD();
    }
    for (i = r + 1; i < 4; i++) {
        if (bits >> sf_ranked[i] & 1) return sf_ranked[i];
        LOOP_PAD();
    }
    return -1;
}

/* True for 1-song-per-row folders (difficulty-filtered song folders):
 * 0=ALL VERSION, 1=EMPRESS, 2=OLD VERSION, 15..21=A-Z, 37..38=FAVORITE,
 * FOLD0..FOLD0+NFOLD-1=MEGAMIX version/CUSTOM folders. */
static s32 sf_is_song_category(u32 cat)
{
    return cat < 3u || (cat >= 15u && cat <= 21u) || (cat >= 37u && cat <= 38u) ||
           (cat >= (u32)FOLD0 && cat < (u32)(FOLD0 + NFOLD));
}

/* Collect per-song available difficulty bitmask for EMPRESS native songs
 * from record 0 (`ctx`). */
static void sf_emp_bits(u8 *ctx, u8 bits[FIRST])
{
    s32 i, n = I32(ctx + 4);
    for (i = 0; i < FIRST; i++) { bits[i] = 0; LOOP_PAD(); }
    for (i = 0; i < n; i++) {
        s32 s = ctx[0x1f8 + i], d = ctx[9 + i];
        if (s < FIRST && d < 5) bits[s] |= (u8)(1u << d);
        LOOP_PAD();
    }
}

/* Rebuild one native 1-song-per-row folder group (5 consecutive LIST records,
 * indexed by difficulty 0..4) in record-0 order so every song present in any
 * of N/H/A/B appears in all 4 difficulty lists using its fallback chart. */
static void sf_rebuild_native_group(u8 *ctx, u8 *group, s32 mode)
{
    u8 mask[FIRST];
    s32 i, r, n, total;
    for (i = 0; i < FIRST; i++) { mask[i] = 0; LOOP_PAD(); }
    for (r = 0; r < 4; r++) {
        u8 *l = group + sf_ranked[r] * LIST;
        n = I32(l + 4);
        I32(l + 4) = 0;
        l[8] = 0xff;
        for (i = 0; i < n; i++) {
            s32 s = l[0x1f8 + i];
            if (s < FIRST) mask[s] |= (u8)(1u << sf_ranked[r]);
            LOOP_PAD();
        }
        LOOP_PAD();
    }
    total = I32(ctx + 4);
    for (i = 0; i < total; i++) {
        s32 s = ctx[0x1f8 + i], cd = ctx[9 + i], sel = 0;
        if (s >= FIRST || sf_diff_rank(cd) < 0 || !mask[s]) continue;
        for (r = 0; r < 4; r++) {
            if (sf_fallback_diff(mask[s], sf_ranked[r]) == cd) sel |= 1 << r;
            LOOP_PAD();
        }
        if (sel) {
            u8 lm = (u8)lamp_mask(s, cd, mode);
            for (r = 0; r < 4; r++) {
                if (sel >> r & 1) {
                    u8 *t = group + sf_ranked[r] * LIST;
                    s32 c = I32(t + 4);
                    if (c < LIST_MAX) {
                        t[0x1f8 + c] = (u8)s;
                        t[9 + c] = (u8)cd;
                        I32(t + 4) = c + 1;
                        t[8] &= lm;
                    }
                }
                LOOP_PAD();
            }
        }
        LOOP_PAD();
    }
}

/* Rebuild all native 1-song-per-row folder groups in `ctx`:
 * ALL VERSION (0), EMPRESS (1), OLD VERSION (2), A-Z (15..21), FAVORITE (37..38). */
static void sf_rebuild_native(u8 *ctx, s32 mode)
{
    s32 j;
    sf_rebuild_native_group(ctx, ctx + 1000, mode);
    sf_rebuild_native_group(ctx, ctx + 6000, mode);
    sf_rebuild_native_group(ctx, ctx + 11000, mode);
    for (j = 0; j < 7; j++) {
        sf_rebuild_native_group(ctx, ctx + 28000 + j * 5000, mode);
        LOOP_PAD();
    }
    for (j = 0; j < 2; j++) {
        sf_rebuild_native_group(ctx, ctx + 78000 + j * 5000, mode);
        LOOP_PAD();
    }
}

#ifndef HOST_TEST
static u32 sf_difficulty_at(u8 *st, u32 slot)
{
    u32 mode = *(u32 *)(st + 0x38);
    u32 val = *(const u32 *)(unsigned long)(0x25d550u + (mode * 5u + slot) * 4u);
    return val == 6u ? 0u : val;
}

static u32 sf_slot_of(u8 *st, u32 diff)
{
    u32 count = *(u32 *)(st + 4);
    for (u32 slot = 0; slot < count; slot++) {
        if (sf_difficulty_at(st, slot) == diff) return slot;
        LOOP_PAD();
    }
    return 0u;
}

/* Called at the two folder-close sites (0x18c7b4, 0x18c920).
 * Restore the saved folder difficulty slot before switching state to folder list (8). */
void sf_close_body(u8 *scene)
{
    u8 *st = MS_STATE;
    if (!st) return;
    if (scene) {
        u32 cur = *(u32 *)(st + 0x0c);
        u32 open = (u8)scene[0x6bc + cur];
        if (sf_saved[0] == open && sf_is_song_category(open)) {
            *(u32 *)(scene + 0x54) = sf_saved[1];
        }
    }
    *(u32 *)(st + 0x3c) = 8u;
}

/* Called after native (song, diff) cursor matching in 0x18fd40 (site 0x19012c).
 * If unmatched in a 1-song folder (because the played song appeared via fallback),
 * locate the row by song id alone and sync the difficulty slot to that row. */
u32 sf_cursor_body(s32 song, u32 cat, u8 *scene, u32 found)
{
    if (!found && sf_is_song_category(cat) && scene && MS_STATE) {
        u32 count = *(u32 *)(scene + 0xd8);
        s8 want = (s8)song;
        for (u32 i = 0; i < count; i++) {
            if ((s8)scene[0xe4 + i] == want) {
                u32 d = (u8)scene[0x2d5 + i];
                *(u32 *)(scene + 0x54) = sf_slot_of(MS_STATE, d);
                *(u32 *)(MS_STATE + 8) = i;
                return 1u;
            }
            LOOP_PAD();
        }
    }
    return found;
}

/* Called at SELECT difficulty-cycle site (0x194e4c).
 * Advance to the next difficulty slot that actually has a chart for `song`
 * (handles songs with non-contiguous difficulties like N+A without H).
 * Returns the slot count for s1. */
u32 sf_select_body(u32 side, s32 song, u8 *scene)
{
    u8 *st = MS_STATE;
    if (!st || !scene) return 0u;
    u32 count = *(u32 *)(st + 4);
    if (!count) return 0u;
    s32 special = song_catalog_row(song) < 0;
    u32 cur = *(u32 *)(scene + 0x54);
    u32 rem = special ? 1u : count;
    u32 found = 0u;
    while (rem) {
        rem--;
        cur++;
        if (cur >= count) cur = 0u;
        if (special) { found = 1u; break; }
        u32 d = sf_difficulty_at(st, cur);
        if (((u32 (*)(s32, u32, u32))0x1e3dc0)(song, side, d) &&
            ((u32 (*)(s32, u32, u32))0x1e3b90)(song, side, d)) {
            found = 1u;
            break;
        }
        LOOP_PAD();
    }
    if (found) *(u32 *)(scene + 0x54) = cur;
    return count;
}
#endif
