/* 最新作風のオプション画面（選曲画面のオプションパネル上に 4 列を重ねて描く）。
 *
 * 値の変更はネイティブの鍵盤処理（0x207df0 / 0x2086a0）に仮想の押下を送って行う。
 * EMPRESS 本来の排他・解禁条件や ReMOD の R-RAN / EX-HARD / A-EASY / LIFT は
 * ネイティブ（と ReMOD のフック）がそのまま処理するので、ここでは値を直接書かない。
 *
 * SP は 4 列（配置/ゲージ/アシスト/表示エリア）、DP は左右パネルをまとめた 6 列
 * （配置(左)/配置(右)/ゲージ/アシスト/FLIP/表示エリア）。鍵盤の割り当ては om_key_map。
 * どの列もループする。白鍵=下（次）、黒鍵=上（前）。1 回の押下で画面上の候補が 1 つ動く（ネイティブの
 * 切り替えを同じフレーム内で目的の候補まで繰り返す）。MOD MENU の MODERN OPTION SCREEN で無効化できる。
 * SELECT: 新画面 <-> DETAIL(ReMOD)。新画面 ON では旧パネルは出さない。ReMOD なしは SELECT 無効。
 * 配置は最新作と同じく、左に TARGET SCORE（スコアグラフの表示対象）のパネル、右に列（om_left）。
 * 新画面・DETAIL を 1 画面で使う間は画面下のグラフ選択を出さず、SELECT 切替の枠を下中央へ（om_gb_hide）。
 * 2 人とも開いているとき（2 PLAYERS / BATTLE）はゲーム本来のグラフ選択枠（画面下）。
 * DP の配置(左/右): ネイティブは片側の鍵盤で左右とも同じ値にするので、反対側を押下の前後で戻す。
 *
 * パネル i (0/1) の状態: 0x7a97d8+4i (4=開)、鍵盤の組 0x7a97f0+4i (bit0=1P 側、bit1=2P 側)。
 * 押下ビットは 1P 側の鍵盤 k が bit k、2P 側が bit 7+k（ネイティブの表 0x2826b0 の上位半語、1cc930 で &0x3fff）、枠オブジェクト 0x7a9808+0x90i (+8 x, +0xa y)。
 * 押下ビット（その フレームに押された鍵盤）は gp-0x7be8（get 0x130950 / set 0x130940）。 */
#define OM_KINDS 5     /* 0=配置 1=ゲージ 2=アシスト 3=表示エリア 4=FLIP */
#define OM_COLS 6      /* 1 画面の最大列数（DP） */
#define OM_MAXV 6
#define OM_NONE 0xffu
/* 見出しは 1 行（STYLE / GAUGE / ASSIST / RANGE / FLIP）。 */
static const char *const om_kind_title[OM_KINDS]={"STYLE","GAUGE","ASSIST","RANGE","FLIP"};
/* 値の表示はゲームのオプションパネルの文字画像（スプライトバンク 0x129）から切り抜いて並べる。
 * DETAIL OPTION（ReMOD）と同じくゲームの文字で描くため（ユーザー指定）。画像に無い単語
 * （OFF / R-RAN / A-EASY / EX-HARD / LIFT）は他の単語の文字を切り抜いて組み立てる。
 * X は 5KEYS の K の右半分（< 形）を左右反転して 2 つ並べて作る。
 * 部品 = {スプライト番号, 文字の左端 x, 幅, フラグ}。フラグ bit0 = 左右反転、bit1 = 直前との間隔 0。 */
struct om_piece {u8 spr,x0,w,flags;};
#define OM_P_FLIP 1u
#define OM_P_TIGHT 2u
#define OM_TEXT_Y0 5   /* スプライト内の文字の上端・下端（大文字の高さ 14 + 余白） */
#define OM_TEXT_Y1 21
#define OMP_O {0x20,64,13,0}
#define OMP_F {0x1c,37,10,0}
#define OMP_R {0x20,41,10,0}
#define OMP_DASH {0x22,40,4,0}
#define OMP_A {0x22,58,13,0}
#define OMP_L {0x1c,48,11,0}
#define OMP_I {0x1c,60,3,0}
#define OMP_T {0x19,56,11,0}
#define OMP_E {0x1b,31,10,0}
#define OMP_RANDOM {0x21,16,80,0}
#define OMP_SRAN {0x22,28,56,0}
#define OMP_RAN {0x22,40,44,0}       /* "-RAN" */
#define OMP_MIRROR {0x20,21,68,0}
#define OMP_EASY {0x1b,31,49,0}
#define OMP_HARD {0x1d,29,51,0}
#define OMP_ASCR {0x18,29,54,0}
#define OMP_5KEYS {0x17,25,60,0}
#define OMP_SUDP {0x24,12,89,0}
#define OMP_HIDP {0x1f,16,82,0}
#define OMP_FLIPW {0x1c,37,38,0}
#define OMP_DOUBLE {0x07,73,74,0}   /* "DOUBLE"（0x1290007） */
#define OMP_BATTLE {0x19,20,70,0}   /* "BATTLE"（0x1290019） */
struct om_word {u8 n,n2;struct om_piece p[6];};  /* n2 != 0 なら p[n..n+n2) を 2 段目に描く */
static const struct om_word om_words[OM_KINDS][OM_MAXV]={
    {{3,0,{OMP_O,OMP_F,OMP_F}},{1,0,{OMP_RANDOM}},{2,0,{OMP_R,OMP_RAN}},{1,0,{OMP_SRAN}},{1,0,{OMP_MIRROR}}},
    {{3,0,{OMP_O,OMP_F,OMP_F}},{3,0,{OMP_A,OMP_DASH,OMP_EASY}},{1,0,{OMP_EASY}},{1,0,{OMP_HARD}},
     {5,0,{OMP_E,{0x17,41,7,OM_P_FLIP},{0x17,41,7,OM_P_TIGHT},OMP_DASH,OMP_HARD}}},
    {{3,0,{OMP_O,OMP_F,OMP_F}},{1,0,{OMP_ASCR}},{1,0,{OMP_5KEYS}},{1,1,{OMP_ASCR,OMP_5KEYS}}},
    {{3,0,{OMP_O,OMP_F,OMP_F}},{1,0,{OMP_SUDP}},{1,0,{OMP_HIDP}},{1,1,{OMP_SUDP,OMP_HIDP}},
     {4,0,{OMP_L,OMP_I,OMP_F,OMP_T}},{4,1,{OMP_L,OMP_I,OMP_F,OMP_T,OMP_SUDP}}},
    {{3,0,{OMP_O,OMP_F,OMP_F}},{1,0,{OMP_FLIPW}},{1,1,{OMP_DOUBLE,OMP_BATTLE}}},
};
static const u8 om_count[OM_KINDS]={5,5,4,6,3};
/* 種類 -> ネイティブ鍵盤（0 起点）: RANDOM=2, ゲージ=4, アシスト=6, SUDDEN/HIDDEN=5, DP FLIP=3 */
static const u8 om_native_key[OM_KINDS]={1,3,5,4,2};
static const u32 om_kind_colour[OM_KINDS]={0x402810,0x104018,0x301038,0x102848,0x383010};
/* 画面の列: SP = 配置/ゲージ/アシスト/表示エリア、DP = 配置(左)/配置(右)/ゲージ/アシスト/FLIP/表示エリア */
struct om_col {u8 kind,side;const char *sub;};
static const struct om_col om_sp_cols[4]={{0,0,0},{1,0,0},{2,0,0},{3,0,0}};
static const struct om_col om_dp_cols[6]={{0,0,"L"},{0,1,"R"},{1,0,0},{2,0,0},{4,0,0},{3,0,0}};
/* 鍵盤 k(0..6) -> 種類と向き。SP: 1/2 配置 3/4 ゲージ 5/6 アシスト 7 表示エリア。
 * DP（左右とも）: 1/2 配置（その側） 3/4 ゲージ 5 アシスト 6 FLIP 7 表示エリア。白鍵=次 黒鍵=前（5/6/7 は DP では次のみ）。 */
static void om_key_map(u32 dp,u32 k,u32 *kind,s32 *dir)
{
    static const u8 sp_kind[7]={0,0,1,1,2,2,3},dp_kind[7]={0,0,1,1,2,4,3};
    *kind=dp?dp_kind[k]:sp_kind[k];
    *dir=(k&1)&&(!dp||k<4)&&k!=6?-1:1;
}

struct om_panel {
    u8 mode;          /* 0=新画面 2=DETAIL（旧パネルは出さない） */
    u8 open;
    u8 col; s8 dir;
    u16 held;         /* 前の フレームに押されていた鍵盤（1P 側 bit0-6、2P 側 bit7-13。押し続けで何度も動かさない） */
    u16 dead[OM_KINDS]; /* その場で到達できなかった値（bit） */
    u32 style;
    u32 snap[14];     /* 押下前の値（1 周して戻ったかの判定用） */
};
static struct om_panel om[2];
static u8 om_dp_detail;  /* DP: 前回揃えた DETAIL 状態 */

#ifndef MOD_MENU_TEST
#define OM_PANEL_STATE(i) (*(volatile u32 *)(unsigned long)(0x7a97d8u+4u*(i)))
#define OM_PANEL_MASK(i) (*(volatile u32 *)(unsigned long)(0x7a97f0u+4u*(i)))
#define OM_PRESS_GET() (((u32 (*)(void))0x130950)())
#define OM_PRESS_SET(v) (((void (*)(u32))0x130940)(v))
#define OM_DETAIL(i) (*(volatile u32 *)(unsigned long)(0xe5e00u+4u*(i)))  /* ReMOD v0.5 の DETAIL 開閉 */
static u32 *om_block(u32 side){return (u32 *)(nm_options(nm_preferences(),nm_style())+side*0x38);}
/* 選曲画面では fs_dp() が使えないのでプレイスタイルで判定（2=DOUBLE 3=DOUBLE BATTLE） */
static u32 om_is_dp(void){u32 s=nm_style();return s==2||s==3;}
#define OM_STYLE() nm_style()
#endif
#ifndef OM_STYLE
#define OM_STYLE() 2u
#endif
/* DOUBLE BATTLE だけの配置（STYLE L / R をまたぐ横長の行。最新作と同じ）:
 *   SYNCHRONIZED RANDOM = 両側 RANDOM＋両側 MIRROR（両乱両鏡。両側のシャッフルが同じ）
 *   SYMMETRIC RANDOM    = 両側 RANDOM＋片側（2P 側）だけ MIRROR（両乱片鏡。両側が左右対称）
 * ネイティブの配置の巡回は DOUBLE BATTLE で RANDOM＋MIRROR（両側同じ）を通るので、SYNCHRONIZED は
 * そこへ送るだけ。SYMMETRIC はそこから 1P 側の MIRROR（+8）だけを外す。 */
#define OM_SYNC 5u
#define OM_SYM 6u
#ifndef MOD_MENU_TEST
static u32 om_combo(void)
{
    if(OM_STYLE()!=3)return OM_NONE;
    const u32 *l=om_block(0),*r=om_block(1);
    if(l[1]!=1||r[1]!=1)return OM_NONE;
    if(l[2]&&r[2])return OM_SYNC;
    if(!l[2]&&r[2])return OM_SYM;
    return OM_NONE;
}
#else
#define om_combo() OM_NONE
#endif
/* 種類ごとの候補の数（DOUBLE BATTLE の配置は SYNCHRONIZED / SYMMETRIC の 2 つが増える） */
static u32 om_nv(u32 kind){return kind==0&&OM_STYLE()==3?7u:om_count[kind];}

/* 現在値を種類ごとの候補番号に変換（候補外の組み合わせは OM_NONE）。 */
static u32 om_decode(const u32 *o,u32 col)
{
    /* DP の FLIP 列: OFF / FLIP（+0x30）/ DOUBLE BATTLE（プレイスタイル 3）。ネイティブの 3 鍵はこの順に
       巡回する（DOUBLE BATTLE は 0x20e690 がスタイルを切り替え、ブロックも DOUBLE BATTLE 用に変わる）。
       DOUBLE BATTLE 中の FLIP は候補に入れない（通過するだけ）。 */
    if(col==4){if(OM_STYLE()==3)return o[12]?OM_NONE:2;return o[12]==0?0:o[12]==1?1:OM_NONE;}
    u32 f=((const u8 *)o)[0x37];
    if(col==0){u32 r=o[1],m=o[2],c=om_combo();if(c!=OM_NONE)return c;
        if(r==5)return m?OM_NONE:2;if(r==3||r==4)return m?OM_NONE:3;if(r==1||r==2)return m?OM_NONE:1;return m?4:0;}
    if(col==1){u32 e=o[5],h=o[6];
        if(h)return (h==3||(f&2))?4:3;if(e)return (e==2||(f&1))?1:2;return 0;}
    if(col==2){u32 a=o[7],k=o[8];return a&&k?3:a?1:k?2:0;}
    /* +0xc = HIDDEN 系（2=HID+ 3=LIFT[ReMOD]）、+0x10 = SUDDEN 系（2=SUD+）。
     * 現行作に無い通常の SUDDEN / HIDDEN（値 1）は候補に入れない。 */
    {u32 h=o[3],s=o[4];
        if(s==1||h==1)return OM_NONE;
        if(!h)return s?1:0;
        if(h==2)return s?3:2;
        if(h==3)return s?5:4;
        return OM_NONE;}
}

static u32 om_snap_same(const struct om_panel *p,const u32 *o)
{
    for(u32 i=0;i<14;i++){LOOP_PAD();if(p->snap[i]!=o[i])return 0;}return 1;
}

/* 次に狙う候補（到達不能とわかったものは飛ばす）。全滅なら現在値。 */
static u32 om_step(const struct om_panel *p,u32 col,u32 from,s32 dir)
{
    u32 n=om_nv(col),v=from<n?from:0;
    for(u32 i=0;i<n;i++){LOOP_PAD();v=(v+n+(u32)dir)%n;if(!(p->dead[col]&(1u<<v))||v==from)return v;}
    return from;
}

#ifndef MOD_MENU_TEST
/* 0x2076ac / 0x2076bc（パネルごとのネイティブ鍵盤処理呼び出し）から。fn は元の関数。 */
void om_dispatch(u8 *st,u32 panel,u32 mask,u32 fn)
{
    void (*native)(u8 *,u32,u32)=(void (*)(u8 *,u32,u32))(unsigned long)fn;
    u32 i=panel&1;
    struct om_panel *p=&om[i];
    u32 style=nm_style();
    if(!p->open||p->style!=style){p->open=1;p->style=style;for(u32 c=0;c<OM_KINDS;c++){LOOP_PAD();p->dead[c]=0;}}

    if(!menu_control.options.modern_opt){native(st,panel,mask);return;}
    /* SELECT の切り替え。DP は左右 2 枚で 1 画面なので状態を om[0] に共有する。 */
    u32 dp=om_is_dp();struct om_panel *mp=dp?&om[0]:p;
    /* 新画面 ON のときは旧パネルを出さない（ユーザー指定）。
       SELECT は ReMOD の DETAIL 開閉にそのまま任せ、新画面 ⇔ DETAIL を往復する。
       ReMOD なしでは SELECT は何もしない。 */
    if(remod_state[1]&&dp){
        /* DP は左右の DETAIL を揃え、片側だけ旧パネルが残らないようにする */
        u32 a=OM_DETAIL(0)!=0,b=OM_DETAIL(1)!=0,last=om_dp_detail;
        if(a!=b){u32 v=(a!=last)?a:b;OM_DETAIL(0)=v;OM_DETAIL(1)=v;}
        om_dp_detail=OM_DETAIL(0)!=0;
    }
    mp->mode=(remod_state[1]&&OM_DETAIL(i))?2:0;
    if(mp->mode){native(st,panel,mask);return;}

    /* このパネルが受け持つ鍵盤（1P 側 bit0-6 / 2P 側 bit7-13） */
    u32 mine=((mask&1)?0x7fu:0)|((mask&2)?0x3f80u:0);
    u32 saved=OM_PRESS_GET(),keys=saved&mine,out=saved&~mine;
    /* この フレーム本来の処理（この側の鍵盤は渡さない） */
    OM_PRESS_SET(out);
    native(st,panel,mask);
    {u32 down=keys&~p->held;p->held=(u16)keys;keys=down;}  /* 押した瞬間だけ（押下ビットは押している間立つことがある） */
    if(keys){
        /* 1 回の押下で画面上の候補を 1 つだけ動かす。ネイティブの切り替えは候補に無い値も通るので、
           目的の候補に着くまでネイティブの鍵盤処理を同じ フレーム内で繰り返し呼ぶ（途中の値は描かれない）。
           押下ビットはこの側の 1 鍵だけにして、他の入力を重ねて処理しない。 */
        u32 b=0,kind;s32 dir;while(!(keys&(1u<<b))){LOOP_PAD();b++;}
        u32 deck=b>=7,k=b-deck*7,shift=deck*7;   /* 押した鍵盤の側（0=1P 側 1=2P 側）と番号 */
        om_key_map(dp,k,&kind,&dir);
        /* 値を読むオプションの側: SP はその側、DP は配置だけ押した側（L/R）でほかは左（画面の列と同じ） */
        u32 side=dp?(kind==0?deck:0):deck,*o=om_block(side);
        u32 cur=om_decode(o,kind);
        p->col=(u8)kind;p->dir=(s8)dir;
        u32 start=cur==OM_NONE?0:cur,target=om_step(p,kind,start,dir);
        if(cur==OM_NONE)target=dir>0?0:om_nv(kind)-1;
        for(u32 w=0;w<14;w++){LOOP_PAD();p->snap[w]=o[w];}
        /* DP の配置: ネイティブは片側の鍵盤で左右とも同じ値にするので、反対側（+4 RANDOM, +8 MIRROR）を戻す */
        /* DOUBLE BATTLE の SYNCHRONIZED / SYMMETRIC は左右をまとめて変えるので、それに入る・出るときは戻さない */
        u32 *other=om_block(side^1),keep1=other[1],keep2=other[2],guard=dp&&kind==0&&start<OM_SYNC&&target<OM_SYNC;
        u32 goal=target==OM_SYM?OM_SYNC:target;   /* SYMMETRIC は SYNCHRONIZED まで送ってから片側の MIRROR を外す */
        /* DP の 3 鍵（FLIP 列）は DOUBLE ⇔ DOUBLE BATTLE も切り替え、オプションのブロックがスタイルごとに
           変わるので、毎回いまのスタイルのブロックを読み直す。1 周の判定はスタイルが元のときだけ。 */
        for(u32 n=0;n<24&&cur!=goal;n++){LOOP_PAD();
            OM_PRESS_SET(1u<<(om_native_key[kind]+shift));
            native(st,panel,mask);
            if(guard){other[1]=keep1;other[2]=keep2;}
            o=om_block(side);
            cur=om_decode(o,kind);
            if(cur!=goal&&nm_style()==style&&om_snap_same(p,o)){
                /* 1 周して戻った: その候補はこの状態では選べない */
                p->dead[kind]|=(u16)(1u<<target);
                if(target==OM_SYM)p->dead[kind]|=(u16)(1u<<OM_SYNC);
                u32 t=om_step(p,kind,target,dir);
                if(t==start||t==target)break;
                target=t;goal=target==OM_SYM?OM_SYNC:target;
                guard=dp&&kind==0&&start<OM_SYNC&&target<OM_SYNC;
            }
        }
        if(target==OM_SYM&&cur==OM_SYNC)om_block(0)[2]=0;
    }
    OM_PRESS_SET(saved);
}

/* 幅 w に収まる文字送り（7 から最小 5 まで詰める）。 */
static u32 om_step_for(u32 len,s32 w){u32 st=7;while(st>5&&(s32)(len*st)>w){LOOP_PAD();st--;}return st;}
static void om_text(const char *t,u32 colour,s32 x,s32 y,s32 w,u32 alpha)
{
    u32 len=mm_length(t),st=om_step_for(len,w-4);
    fs_text_sized(t,colour,x+(w-(s32)(len*st))/2,y,alpha,st,0,2,0,0);
}
/* 部品の並びの幅（拡大率 100 のとき） */
static s32 om_pieces_w(const struct om_piece *p,u32 n)
{
    s32 w=0;for(u32 i=0;i<n;i++){LOOP_PAD();w+=p[i].w+((i&&!(p[i].flags&OM_P_TIGHT))?1:0);}return w;
}
/* 部品を左から並べて描く。x,y = 文字の左上、sc = 拡大率（%）。切り抜きは画面座標の矩形で行う。 */
static void om_pieces(const struct om_piece *p,u32 n,s32 x,s32 y,s32 sc,u32 alpha)
{
    s32 cx=x*100;   /* 1/100 px 単位で進める */
    for(u32 i=0;i<n;i++){LOOP_PAD();
        if(i&&!(p[i].flags&OM_P_TIGHT))cx+=sc;
        /* 切り抜きは実際に描く位置（整数に丸めた原点）から求め、文字の内側に収める（左端は切り上げ、
           右端は切り捨て）。cx から求めると原点の丸めの分だけずれ、縮小時（2 人表示など）に隣の文字
           （OFF の右、FLIP の L、RAN の N など）の縦線が 1px 見える */
        s32 a0=p[i].x0*sc,a1=(p[i].x0+p[i].w)*sc,gx,l,r;
        if(p[i].flags&OM_P_FLIP){gx=(cx+a1)/100;l=gx-a1/100;r=gx-(a0+99)/100;}  /* 反転: 原点から左へ伸びる */
        else {gx=(cx-a0)/100;l=gx+(a0+99)/100;r=gx+a1/100;}
        s32 ph=((OM_TEXT_Y1-OM_TEXT_Y0)*sc+99)/100;
        short clip[4]={(short)l,(short)y,(short)(r-l),(short)ph};
        s32 sy=y-OM_TEXT_Y0*sc/100;
        fs_native_glyph(0x1290000u|p[i].spr,gx,sy,(p[i].flags&OM_P_FLIP)?-sc:sc,sc,0,0,alpha,0,2,clip,0);  /* 負の拡大率で左右反転 */
        cx+=p[i].w*sc;
    }
}
/* 値を 1 つ、セル (x,y,w,h) の中央に描く。sc = 画面で揃えた拡大率（%）。2 段の値は縮小して上下に。 */
static void om_word_draw(const struct om_word *wd,s32 x,s32 y,s32 w,s32 h,u32 alpha,s32 sc)
{
    const s32 th=OM_TEXT_Y1-OM_TEXT_Y0;
    if(!wd->n2){
        s32 ww=om_pieces_w(wd->p,wd->n);if(ww*sc/100>w-8)sc=(w-8)*100/ww;
        om_pieces(wd->p,wd->n,x+(w-ww*sc/100)/2,y+(h-th*sc/100)/2,sc,alpha);return;
    }
    s32 w1=om_pieces_w(wd->p,wd->n),w2=om_pieces_w(wd->p+wd->n,wd->n2),ww=w1>w2?w1:w2,s2=(h-2)*50/th;
    if(s2<sc)sc=s2;
    if(ww*sc/100>w-8)sc=(w-8)*100/ww;
    s32 lh=th*sc/100,yy=y+(h-lh*2)/2;
    om_pieces(wd->p,wd->n,x+(w-w1*sc/100)/2,yy,sc,alpha);
    om_pieces(wd->p+wd->n,wd->n2,x+(w-w2*sc/100)/2,yy+lh,sc,alpha);
}
/* 1 段の値がすべてセル幅 w に収まる拡大率（画面内の文字の大きさを揃える） */
static s32 om_fit_scale(const struct om_col *cols,u32 n,s32 w)
{
    s32 sc=100;
    for(u32 c=0;c<n;c++){LOOP_PAD();u32 kind=cols[c].kind;
        for(u32 v=0;v<om_count[kind];v++){LOOP_PAD();
            const struct om_word *wd=&om_words[kind][v];if(wd->n2)continue;
            s32 ww=om_pieces_w(wd->p,wd->n);if(ww*sc/100>w-8)sc=(w-8)*100/ww;
        }
    }
    return sc;
}
#define OM_RH 28     /* 背景の高さを DETAIL OPTION（ネイティブのパネル）に合わせた行の高さ */
#define OM_TOP 26
#define OM_LIST (OM_MAXV*OM_RH)                /* 値の並ぶ高さ */
#define OM_H (OM_TOP+OM_LIST+50)
/* 背景は DETAIL OPTION（＝ネイティブのパネル）と同じスプライト。ネイティブ（0x209e40 / 0x209330）は
 * パネル 0 を左に左右反転、パネル 1 を右にそのまま置く: 0x1290000 = 背景 287x277（y=90）、
 * 0x1290001 = 点滅する光 287x250（y=110、不透明度 |sin 2t|×100 の加算＋80 の通常の 2 回）、
 * 0x129004a / 0x129004b = 見出し「GAME OPTION SETTING」（左用 x=173 / 右用 x=353+7）。t = 0x7a9ce8 のカウンタ。
 * 画面を左右半分（各 320）に分け、side 0 = 左半分（反転）、side 1 = 右半分。横は 320/287 に広げる。
 * 画面全体を使うレイアウトでは見出しは左半分の 1 つだけ（head）。 */
#define OM_Y0 105      /* 列の領域の上端（ネイティブの枠 y=0x5f + 10）。枠オブジェクトは旧パネルを描かないと未設定なので固定 */
#define OM_BG_W 287
#define OM_BG_SC (320*100/OM_BG_W)
#define OM_BG_SC2 (322*100/OM_BG_W)   /* 中央側へ 2px 伸ばした拡大率 */
#define OM_BG_Z 4      /* 背景の段（列の矩形 3 の奥、ネイティブのパネル 8..11 より手前） */
static u32 om_tick(void){return *(volatile u32 *)(unsigned long)0x7a9ce8u;}
/* |sin(d 度)| × m（Bhaskara の近似、整数のみ） */
static s32 om_sin(u32 d,s32 m){s32 x=(s32)(d%180u),q=x*(180-x);return m*4*q/(40500-q);}
static void om_bg(u32 side,s32 dx,u32 head)
{
    /* 内側の端（画面中央）はスプライトの縁が暗いので、2px 内側まで伸ばして半分の矩形で切り抜く */
    s32 x=side?320+dx:dx,glow=om_sin(om_tick()*2u,100);
    s32 ox=side?x-2:x+322,sx=side?OM_BG_SC2:-OM_BG_SC2;   /* 反転は負の拡大率（原点の右側が左へ伸びる） */
    short clip[4]={(short)x,0,320,448};
    fs_native_glyph(0x1290000u,ox,90,sx,100,0,0,100,0,2,clip,OM_BG_Z);
    fs_native_glyph(0x1290001u,ox,110,sx,100,0,0,glow,100,2,clip,OM_BG_Z);
    fs_native_glyph(0x1290001u,ox,110,sx,100,0,0,80,20,2,clip,OM_BG_Z);
    if(!head)return;
    if(side)fs_native_glyph(0x129004bu,x+7,90,100,100,0,0,100,0,2,0,0);
    else fs_native_glyph(0x129004au,x+173*OM_BG_SC/100,90,100,100,0,0,100,0,2,0,0);
}
/* 2 人とも開いているときはネイティブ（＝ DETAIL OPTION）と同じ幅・位置のパネル（ユーザー指定）:
 * side 0 = x 0..287（反転）、side 1 = x 353..640。見出しもネイティブの位置。 */
#define OM_NX1 353
static void om_bg_native(u32 side,s32 dx)
{
    s32 x=(side?OM_NX1:0)+dx,ox=side?x:x+OM_BG_W,sx=side?100:-100,glow=om_sin(om_tick()*2u,100);
    fs_native_glyph(0x1290000u,ox,90,sx,100,0,0,100,0,2,0,OM_BG_Z);
    fs_native_glyph(0x1290001u,ox,110,sx,100,0,0,glow,100,2,0,OM_BG_Z);
    fs_native_glyph(0x1290001u,ox,110,sx,100,0,0,80,20,2,0,OM_BG_Z);
    if(side)fs_native_glyph(0x129004bu,x+7,90,100,100,0,0,100,0,2,0,0);
    else fs_native_glyph(0x129004au,x+173,90,100,100,0,0,100,0,2,0,0);
}
/* 選択中のランプの明るさ: ネイティブのカーソル（0x209864）と同じ 50 + |sin t|×50 */
static s32 om_lamp(void){return 50+om_sin(om_tick(),50);}
/* 列を並べて描く。x0,y0 = 列の領域の左上、w = 領域の幅。 */
static void om_draw_cols(const struct om_col *cols,u32 n,s32 x0,s32 y0,s32 w,s32 panel)
{
    /* 行の高さ: 値の並ぶ高さ（OM_LIST）を最多の候補数で割る（DOUBLE BATTLE の配置は 7 行） */
    u32 rows=OM_MAXV;for(u32 c=0;c<n;c++){LOOP_PAD();u32 v=om_nv(cols[c].kind);if(v>rows)rows=v;}
    const s32 gap=3,rh=OM_LIST/(s32)rows,top=y0+OM_TOP,cw=(w-6-(s32)(n-1)*gap)/(s32)n,sc=om_fit_scale(cols,n,cw-4);
    for(u32 c=0;c<n;c++){LOOP_PAD();
        const struct om_col *col=&cols[c];u32 kind=col->kind,nv=om_nv(kind);
        const struct om_panel *p=&om[panel>=0?(u32)panel:col->side];  /* 到達不能の記録はパネル単位 */
        s32 x=x0+3+(s32)c*(cw+gap);
        const u32 *o=om_block(col->side);u32 cur=om_decode(o,kind);
        /* 見出し（DP の配置は " L" / " R" を付ける） */
        char title[12];u32 tn=0;mm_append(title,11,&tn,om_kind_title[kind],mm_length(om_kind_title[kind]));
        if(col->sub){mm_append(title,11,&tn," ",1);mm_append(title,11,&tn,col->sub,1);}
        om_text(title,1,x,y0+8,cw,100);
        for(u32 v=0;v<nv;v++){LOOP_PAD();
            s32 yy=top+(s32)v*rh;u32 on=v==cur,dead=(p->dead[kind]>>v)&1;
            if(kind==0&&v>=OM_SYNC){
                /* SYNCHRONIZED / SYMMETRIC: STYLE L の列から R の列までの横長の行を 1 つだけ（L の列で描く）。
                 * ゲームの文字画像に Z が無いので、文字はフォント（見出しと同じ）で描く */
                if(col->side)continue;
                s32 ww=cw*2+gap;
                if(on)fs_native_glyph(0x1290026u,x+2,yy,(ww-4)*100/106,(rh-4)*100/20,0,0,om_lamp(),100,2,0,0);
                om_text(v==OM_SYNC?"SYNCHRONIZED RANDOM":"SYMMETRIC RANDOM",0,x+2,yy+(rh-4)/2-5,ww-4,dead&&!on?40:100);
                short wcell[4]={(short)(x+2),(short)yy,(short)(ww-4),(short)(rh-4)};
                menu_native_rect(wcell,0x000000,103,3);
                short wedge[4]={(short)(x+1),(short)(yy-1),(short)(ww-2),(short)(rh-2)};
                menu_native_rect(wedge,0x585860,102,3);
                continue;
            }
            /* 選択中はネイティブのパネルと同じオレンジのスプライトを文字の手前に加算で重ねる
             * （白文字はそのまま、文字画像の黒い地はオレンジになる）。同じ段では先に描いたものが手前。
             * 0x12fdd0 は第 8・第 9 引数（t3 と stack+0）の和が 100 を超えると加算になる
             * （ネイティブのカーソル 0x209a24 も 100 前後,100）。明るさは画面の点滅に合わせる（om_lamp）。 */
            if(on)fs_native_glyph(0x1290026u,x+2,yy,(cw-4)*100/106,(rh-4)*100/20,0,0,om_lamp(),100,2,0,0);
            om_word_draw(&om_words[kind][v],x+2,yy,cw-4,rh-4,dead&&!on?40:100,sc);
            /* セルは文字画像の背景と同じ黒、外周に細い枠 */
            short cell[4]={(short)(x+2),(short)yy,(short)(cw-4),(short)(rh-4)};
            menu_native_rect(cell,0x000000,103,3);
            short edge[4]={(short)(x+1),(short)(yy-1),(short)(cw-2),(short)(rh-2)};
            menu_native_rect(edge,0x585860,102,3);
        }
        /* 鍵盤図: 上段=黒鍵 3、下段=白鍵 4。この列を操作する鍵盤をオレンジで */
        u32 dp=n>4;s32 ky=top+OM_LIST+8,kx=x+(cw-4*14)/2;
        for(u32 k=0;k<7;k++){LOOP_PAD();
            u32 kk;s32 dd;om_key_map(dp,k,&kk,&dd);u32 black=k&1,mine=kk==kind;
            s32 xx=kx+(s32)(k/2)*14+(black?7:0),yk=ky+(black?0:16);
            short key[4]={(short)xx,(short)yk,12,15};
            menu_native_rect(key,mine?0xa06010:black?0x202028:0x606068,105,3);
        }
        short colbox[4]={(short)x,(short)(y0+2),(short)cw,(short)(OM_H-6)};
        menu_native_rect(colbox,om_kind_colour[kind],101,3);
    }
}

/* 左パネル「TARGET SCORE」（スコアグラフの表示対象）。最新作と同じく画面左に縦の一覧。
 * 一覧の中身（項目・名前・スクロール）はゲームの描画 0x20ee70 をそのまま使い、その描画呼び出しを
 * songdb.S の om_gb_hook -> om_gb_call で受けて、ラベルだけをこのパネルの中へ配置し直す
 * （元の 17px 間隔を OM_RH 間隔へ。中央の行が選択中）。画面下の元のグラフ選択は描かない。
 * 一覧は build_vdisc.py の WORDS で 5 行から 7 行に増やしてある（元の配置では切り抜きの外）。 */
#define OM_LX 6               /* 左パネルの左端 */
#define OM_LW 150             /* 左パネルの幅（ラベルは最大でおよそ 115px） */
#define OM_RX (OM_LX+OM_LW+4) /* 右側（オプションの列）の左端 */
#define OM_GB_LABEL 0xb8      /* 元のラベルの左端 x */
#define OM_GB_ROW 17          /* 元の行間 */
#define OM_GB_MID 43          /* 元の中央の行（選択中）のラベル y（グラフ枠の上端から） */
#define OM_SEL_DX (-129)      /* 「セレクトボタンで切替」の枠（元の x 353..556）を画面中央へ */
u32 om_gb_on;                 /* 左パネル表示中（TARGET SCORE のラベルを左パネルへ移す） */
/* 新画面を 1 画面で使っている間（DETAIL OPTION 表示中も含む。2 人とも開いた表示は除く）。
 * 画面下のグラフ選択を描かず、「セレクトボタンで切替」を中央へ移す（ユーザー指定） */
static u32 om_gb_hide;
/* 旧パネル本体を描かないパネル（bit i = パネル i）。songdb.S の om_panel_sp_hook / om_panel_dp_hook /
 * om_panel_remod_hook が a0（パネル番号）で見る。開閉の状態によらず新画面を使う間は立てたままにして、
 * 開き始めの 1 フレーム目から旧パネルを出さない（パネルの描画は om_draw より先に呼ばれる）。 */
u32 om_body_off;
/* 選曲バーを畳まない（songdb.S の om_*_fold_hook / om_*_unfold_hook が見る）。開くときに畳まなかったので
 * 閉じるときの展開も飛ばす。開閉の途中で切り替わらないよう、パネルが 2 枚とも閉じているときだけ更新する。 */
u32 om_keep_wheel;
static s32 om_gb_x,om_gb_y;   /* 中央の行のラベルの左上 */
static short om_gb_clip[4];   /* 一覧の切り抜き */
u32 om_gb_call(s32 *r,u8 *csp,u32 ra)
{
    u32 site=ra-8,text=site==0x20f330||site==0x20f3e4||site==0x20f468;
    u32 target=text?0x1e1730u:(site==0x20f088&&remod_state[1])?0xe19e8u:0x12fdd0u;
    if(!om_gb_hide)return target;
    /* 「セレクトボタンで切替」の枠（0x20f088、ReMOD ありは 0xe19e8 が DETAIL の枠を描く）と中身（0x20f0d0）は
     * 画面下の中央へ移す（ユーザー指定）。a1 = x */
    if(site==0x20f088||site==0x20f0d0){r[1]+=OM_SEL_DX;return target;}
    /* 画面下のグラフ選択（TARGET SCORE）は左パネルと重複するので描かない（ユーザー指定）。ラベルだけ左パネルへ */
    if(!om_gb_on||(!text&&site!=0x20f4bc))return 0;   /* DETAIL 表示中はラベルも出さない */
    s32 base=*(s32 *)(csp+0x100);                /* グラフ枠の上端 y（スライドイン中も追従） */
    s32 *px=text?&r[2]:&r[1],*py=text?&r[3]:&r[2],off=text?8:0;  /* 文字はラベルより 8 下 */
    *px=om_gb_x+(*px-OM_GB_LABEL);
    *py=om_gb_y+off+(*py-base-OM_GB_MID-off)*OM_RH/OM_GB_ROW;
    /* 切り抜きと手前・奥の段（0 = 最前面。こちらの矩形より手前に出す） */
    if(text){r[7]=(s32)(unsigned long)om_gb_clip;((u32 *)csp)[0]=0;((u32 *)csp)[1]=0;}
    else{((u32 *)csp)[4]=(u32)(unsigned long)om_gb_clip;((u32 *)csp)[6]=0;((u32 *)csp)[7]=0;}
    return target;
}
static void om_left(s32 dx,s32 y0)
{
    const s32 x=OM_LX+dx+3,w=OM_LW-6,top=y0+OM_TOP;
    om_text("TARGET SCORE",1,x,y0+8,w,100);
    /* 一覧: 中央の行を選択中としてオレンジで固定、項目は上下にスクロールする */
    s32 cy=top+(OM_LIST-OM_RH)/2+2;
    om_gb_x=x+10;om_gb_y=cy+(OM_RH-4-OM_GB_ROW)/2;
    om_gb_clip[0]=(short)(x+2);om_gb_clip[1]=(short)top;om_gb_clip[2]=(short)(w-4);om_gb_clip[3]=(short)(OM_LIST-4);
    fs_native_glyph(0x1290026u,x+2,cy,(w-4)*100/106,(OM_RH-4)*100/20,0,0,om_lamp(),100,2,0,0);
    short sel[4]={(short)(x+1),(short)(cy-1),(short)(w-2),(short)(OM_RH-2)};
    menu_native_rect(sel,0x585860,102,3);
    short well[4]={(short)(x+2),(short)top,(short)(w-4),(short)(OM_LIST-4)};
    menu_native_rect(well,0x000000,103,3);
    /* 下の段（右の列の鍵盤図と同じ高さ）に操作 */
    s32 hy=top+OM_LIST+8;
    om_text("TURNTABLE: CHANGE",0,x,hy,w,100);
    if(remod_state[1])om_text("SELECT: DETAIL",0,x,hy+16,w,100);
    short box[4]={(short)(OM_LX+dx),(short)(y0+2),(short)OM_LW,(short)(OM_H-6)};
    menu_native_rect(box,0x281828,101,3);
}
/* 選曲画面の描画（menu_draw_call）から。開いているパネルに列を重ねる。
 * 開閉中（状態 3 / 6）もネイティブと同じスライド量で画面外から出し入れし、旧パネルは一度も見せない。 */
static u32 om_visible(u32 i){u32 st=OM_PANEL_STATE(i);return st==3||st==4||st==6;}
/* パネル i のスライド量（ネイティブの 0x209398: 0x7a97c0+4i − 0x124、パネル 1 は符号反転）。
 * ネイティブ・DETAIL OPTION と同じく、パネル 0 は左から、パネル 1 は右から出入りする。 */
static s32 om_slide(u32 i)
{
    s32 d=(s32)(short)(*(volatile u32 *)(unsigned long)(0x7a97c0u+4u*i)-0x124u);
    return i?-d:d;
}
static void om_draw(void)
{
    u32 left=0,off=0,hide=0;
    if(OM_PANEL_STATE(0)<=1&&OM_PANEL_STATE(1)<=1)om_keep_wheel=fs_font_ready()&&menu_control.options.modern_opt;
    if(fs_font_ready()&&menu_control.options.modern_opt){
        u32 dp=om_is_dp();
        for(u32 i=0;i<2;i++){LOOP_PAD();
            if(OM_PANEL_STATE(i)!=4)om[i].open=0;
            if(OM_PANEL_STATE(i)<=1&&(!dp||i==0))om[i].mode=0;  /* 閉じたら DETAIL から戻す（閉じる途中は DETAIL のまま） */
        }
        const s32 y0=OM_Y0;
        hide=dp?om_visible(0)||om_visible(1):om_visible(0)!=om_visible(1);
        if(dp){
            /* DP: 左右 2 枚のパネルを 1 画面にまとめて 6 列 */
            if(!om[0].mode){
                off=3;
                if(om_visible(0)&&om_visible(1)){
                    s32 dx=om_slide(0);
                    left=1;om_left(dx,y0);om_draw_cols(om_dp_cols,6,OM_RX+dx,y0,640-6-OM_RX,-1);om_bg(0,dx,1);om_bg(1,dx,0);
                }
            }
        }else{
            /* 1 人分だけ開いているときは左に TARGET SCORE、右に列。
             * 2 人とも開いているときは画面を左右に分けて、各パネルの側に列だけ */
            u32 both=om_visible(0)&&om_visible(1);
            for(u32 i=0;i<2;i++){LOOP_PAD();
                if(om[i].mode)continue;
                off|=1u<<i;
                if(!om_visible(i))continue;
                u32 side=(OM_PANEL_MASK(i)&1)?0:1;
                struct om_col cols[4];for(u32 c=0;c<4;c++){LOOP_PAD();cols[c]=om_sp_cols[c];cols[c].side=(u8)side;}
                s32 dx=om_slide(i);
                if(both){
                    /* 1P 側を左、2P 側を右に、DETAIL OPTION と同じ幅・位置で（パネルの位置は 2 枚とも
                     * 左寄りのことがあるので側で決める） */
                    s32 x0=(side?OM_NX1:0)+dx+4;
                    om_draw_cols(cols,4,x0,y0,OM_BG_W-8,(s32)i);om_bg_native(side,dx);
                }
                else{left=1;om_left(dx,y0);om_draw_cols(cols,4,OM_RX+dx,y0,640-6-OM_RX,(s32)i);om_bg(0,dx,1);om_bg(1,dx,0);}
            }
        }
    }
    om_gb_on=left;om_gb_hide=hide;om_body_off=off;
}
#endif
