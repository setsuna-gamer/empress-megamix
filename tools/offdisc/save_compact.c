/* Included by save_runtime.c. The existing native UI owns libmc and the frozen
 * aggregate. This layer never writes legacy files or runs during PLAY. */
#include "profile_mc.h"
#include "profile_location.h"

/* Launcher ABI2: version, format (1 legacy / 2 compact), fresh-create UUID.
 * Apply after prepared-cache restore. Actual profile UUID is read from LOAD. */
u32 save_profile_config[6]={2,1,0,0,0,0};
ml_target save_location={ML_SCHEMA,0,0,0,{0},{0},{0}};
static s32 pc_new_load_used;
#define PC_RECORD_BUDGET (4u*1024u*1024u)
#define PC_OPAQUE_BUDGET (512u*1024u)
typedef struct pc_domain {struct pc_domain *next;mp_section section;u8 *data;} pc_domain;
typedef struct {
    mp_transaction *transaction;mp_work *work;mp_mc card;mp_storage storage;
    mp_info input;mp_source source;mp_visitor visitor;
    cp_record *records;u32 count;u8 *native;
    pc_domain *domains,**tail;u32 opaque_bytes;
    s32 loading,phase,created,probe,native_seen,charts_seen;
} pc_job_t;
static pc_job_t *pc_job;
static pc_domain *pc_domains;
static u8 pc_uuid[16];static mp_u64 pc_sequence;
static s32 pc_selected;
static char pc_path_a[64],pc_path_b[64];
static const char *const pc_paths[]={pc_path_a,pc_path_b};
static const u8 pc_name[]="MEGAMIX";
static s32 pc_enabled(void){return save_profile_config[0]==2 && save_profile_config[1]==2;}
static void *pc_allocate(u32 n)
{
    if(n>0x7fffff80u)return 0;
    void *raw=malloc_(n+64);if(!raw)return 0;
    void *p=(void *)(((unsigned long)raw+64)&~63ul);((void **)p)[-1]=raw;return p;
}
static void pc_release(void *p){if(p)free_(((void **)p)[-1]);}
static void pc_domains_free(pc_domain *d)
{while(d){pc_domain *next=d->next;if(d->data)free_(d->data);free_(d);d=next;LOOP_PAD();}}
static void pc_forget(void)
{pc_domains_free(pc_domains);pc_domains=0;pc_selected=0;pc_sequence=0;}
static void pc_job_free(void)
{
    if(!pc_job)return;
    if(pc_job->loading){pc_domains_free(pc_job->domains);if(pc_job->records)free_(pc_job->records);}
    pc_release(pc_job->transaction);pc_release(pc_job->work);pc_release(pc_job);pc_job=0;
}
static s32 pc_error(s32 r)
{
    return r==MP_OK?0:r==MP_SPACE?11:r==MP_MISSING?12:
           (r==MP_CORRUPT || r==MP_UNSUPPORTED || r==MP_CONFLICT)?6:7;
}
static s32 pc_empty(const u8 *p,u32 n){while(n--){if(*p++)return 0;LOOP_PAD();}return 1;}
static void pc_zero(void *p,u32 n){u8 *q=p;while(n--){*q++=0;LOOP_PAD();}}
/* MY BEST score graphs of charts outside the native 99-song table. The native
 * table (settings+8, 0x200 per song) has no room for added songs, so their
 * graphs live in an optional MP_GRAPHS section of the compact profile: entries
 * of the 16-byte chart identity followed by the native 64-byte record
 * (+0x0e..+0x4e: two spare bytes, best EX score, 60 per-segment gains), sorted
 * by identity. The section is an ordinary resident domain, so LOAD restores it
 * and SAVE writes it; a write during a running SAVE waits in pg_pending. */
#define PG_STRIDE 80u
#define PG_MAX 4096u
static u8 pg_pending[PG_STRIDE];
static u32 pg_pending_on;
static s32 pg_best(const u8 *e){return (short)(e[18]|e[19]<<8);}
/* Sorted fixed-stride sections of the compact profile (MP_GRAPHS, MP_COVERS):
 * entries ordered by their first n key bytes. */
static pc_domain *pd_domain(u32 type,u32 stride)
{
    pc_domain *d=pc_domains,*r=0;
    while(d && d->section.type<type){d=d->next;LOOP_PAD();}
    if(d && d->section.type==type && d->section.version==1 && d->section.stride==stride)r=d;
    LOOP_PAD(); /* no short backward branch into the shared return (EE erratum check) */
    return r;
}
static s32 pd_cmp(const u8 *a,const u8 *b,u32 n)
{
    for(u32 i=0;i<n;i++){if(a[i]!=b[i])return a[i]<b[i]?-1:1;LOOP_PAD();}
    return 0;
}
/* First entry not below key; *found when it is key. */
static u32 pd_find(const pc_domain *d,const u8 *key,u32 n,s32 *found)
{
    u32 lo=0,hi=(u32)d->section.count,stride=d->section.stride;
    while(lo<hi){u32 mid=(lo+hi)>>1;if(pd_cmp(d->data+mid*stride,key,n)<0)lo=mid+1;else hi=mid;LOOP_PAD();}
    *found=lo<(u32)d->section.count && !pd_cmp(d->data+lo*stride,key,n);
    return lo;
}
static const u8 *pd_lookup(u32 type,u32 stride,const u8 *key,u32 n)
{
    pc_domain *d=pd_domain(type,stride);s32 found;u32 i;
    if(!d)return 0;
    i=pd_find(d,key,n,&found);return found?d->data+i*stride:0;
}
static s32 pd_store(u32 type,u32 stride,u32 n,u32 max,const u8 *entry)
{
    pc_domain *d=pd_domain(type,stride),**p;s32 found;u32 count,i,bytes;u8 *v;
    if(!d){
        p=&pc_domains;while(*p && (*p)->section.type<type){p=&(*p)->next;LOOP_PAD();}
        if(*p && (*p)->section.type==type)return 0; /* another version: keep it untouched */
        if(!(d=malloc_(sizeof *d)))return 0;
        pc_zero(d,sizeof *d);d->section.type=type;d->section.version=1;d->section.stride=stride;
        d->next=*p;*p=d;
    }
    count=(u32)d->section.count;i=pd_find(d,entry,n,&found);
    if(found){ps_copy(d->data+i*stride,entry,stride);return 1;}
    if(count>=max)return 0;
    bytes=(count+1)*stride;if(!(v=malloc_(bytes)))return 0;
    if(i)ps_copy(v,d->data,i*stride);
    ps_copy(v+i*stride,entry,stride);
    if(count>i)ps_copy(v+(i+1)*stride,d->data+i*stride,(count-i)*stride);
    if(d->data)free_(d->data);
    d->data=v;d->section.count=count+1;d->section.bytes=bytes;return 1;
}
static const u8 *pg_lookup(const u8 *id)
{
    if(pg_pending_on && !pd_cmp(pg_pending,id,16))return pg_pending;
    return pd_lookup(MP_GRAPHS,PG_STRIDE,id,16);
}
static s32 pg_store(const u8 *entry){return pd_store(MP_GRAPHS,PG_STRIDE,16,PG_MAX,entry);}
static s32 pg_busy(void){return pc_job && !pc_job->loading;}
static void pg_flush(void)
{
    if(pg_pending_on && !pg_busy()){pg_store(pg_pending);pg_pending_on=0;}
}
/* 0x177750 for songs >= 99: a=table b=song c=style(0 SP,1 DP) d=difficulty
 * e=60 cumulative EX gains (like the native reader: 56 in its loop, then 4)
 * f=best EX score (-1 none). 1 when present. */
unsigned long long pg_read_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d,
                                unsigned long long e,unsigned long long f)
{
    u16 *gain=(u16 *)(unsigned long)(u32)e;short *best=(short *)(unsigned long)(u32)f;
    const u8 *id=(u32)c<2?chart_identity((s32)b,(s32)c,(s32)d):0,*r;u32 i,t=0;
    /* only the player's own table (0x177da0: *(0x7945e0)+8); the rival ghost
     * tables (0x177d60) have nothing for added songs */
    if((u32)a!=*(volatile u32 *)(unsigned long)0x7945e0u+8u)id=0;
    pg_flush();
    r=id?pg_lookup(id):0;
    if(!r || pg_best(r)<0){if(gain)gain[0]=0;if(best)*best=-1;return 0;}
    if(gain)for(i=0;i<60;i++){t+=r[20+i];gain[i]=(u16)t;LOOP_PAD();}
    if(best)*best=(short)pg_best(r);
    return 1;
}
/* The chart of a call on the player's own graph table (a), or 0. */
static const u8 *pg_own(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d)
{
    if((u32)a!=*(volatile u32 *)(unsigned long)0x7945e0u+8u || (u32)c>=2)return 0;
    return chart_identity((s32)b,(s32)c,(s32)d);
}
/* Store one entry now, or after the running SAVE (one waiting slot, like before). */
static void pg_put(const u8 *entry)
{
    if(pg_busy()){ps_copy(pg_pending,entry,PG_STRIDE);pg_pending_on=1;}
    else pg_store(entry);
}
/* The stored entry of a chart, or a fresh one without a graph (best -1). */
static void pg_load(u8 *entry,const u8 *id)
{
    const u8 *r=pg_lookup(id);
    if(r){ps_copy(entry,r,PG_STRIDE);return;}
    pc_zero(entry,PG_STRIDE);ps_copy(entry,id,16);entry[18]=entry[19]=0xff;
}
/* The rest of the native record API for added songs (they returned "none" and
 * dropped writes, so the game never saw a MY BEST of an added song although
 * its graph was kept: no MYBEST row and no best bar in play, FIRST TRY).
 * 0x177ad0: best EX score of the graph record (+0x10), -1 none. Read by the
 * play screen (0x203b68, 0x1f017c, 0x1f0360), option target list, MUSIC
 * RECORDS and the select screen. */
unsigned long long pg_score_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d)
{
    const u8 *id=pg_own(a,b,c,d),*r;
    pg_flush();
    r=id?pg_lookup(id):0;
    return (unsigned long long)(long long)(r?pg_best(r):-1);
}
/* 0x177a60: the record's byte +0x0e (written with the result, 0x1779f0). */
unsigned long long pg_lamp_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d)
{
    const u8 *id=pg_own(a,b,c,d),*r;
    pg_flush();
    r=id?pg_lookup(id):0;
    return r?r[16]:0;
}
/* 0x1779f0: e = the new byte +0x0e. */
unsigned long long pg_lamp_write_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d,
                                      unsigned long long e)
{
    const u8 *id=pg_own(a,b,c,d);u8 entry[PG_STRIDE];
    if(!id)return 0;
    pg_flush();pg_load(entry,id);entry[16]=(u8)e;pg_put(entry);
    return 0;
}
/* 0x177970: clear the record (+0x0e/+0x0f 0, best -1, no gains), like the native. */
unsigned long long pg_reset_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d)
{
    const u8 *id=pg_own(a,b,c,d);u8 entry[PG_STRIDE];
    if(!id)return 0;
    pg_flush();
    if(!pg_lookup(id))return 0;
    pc_zero(entry,PG_STRIDE);ps_copy(entry,id,16);entry[18]=entry[19]=0xff;pg_put(entry);
    return 0;
}
/* 0x1778c0 for songs >= 99: e=60 per-segment gains, f=EX score. Like the
 * native writer, keep the stored graph when the new score is lower. */
unsigned long long pg_write_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d,
                                 unsigned long long e,unsigned long long f)
{
    const u8 *id=(u32)c<2?chart_identity((s32)b,(s32)c,(s32)d):0,*old;u8 entry[PG_STRIDE];(void)a;
    if(!id || !e)return 0;
    pg_flush();
    if((old=pg_lookup(id))){if((short)f<pg_best(old))return 0;ps_copy(entry,old,PG_STRIDE);}
    else pc_zero(entry,PG_STRIDE);
    ps_copy(entry,id,16);entry[18]=(u8)f;entry[19]=(u8)(f>>8);ps_copy(entry+20,(const u8 *)(unsigned long)(u32)e,60);
    pg_put(entry);
    return 0;
}
/* SUDDEN+ positions of songs outside the native 99-song table. The native
 * per-song store (0x19b530 read / 0x19b620 write; style class 0 and 1, class 2
 * is one value for every song) has no room for added songs, which therefore
 * always restarted at 40. They live in an optional MP_COVERS section: the song
 * key (the identity of its first chart, SP N..X then DP N..X), class, side and
 * the position (16..320, like the native writer), sorted by the first 18 bytes.
 * Writes during a running SAVE wait in cv_pending. */
#ifndef MP_COVERS
#define MP_COVERS 7u
#endif
#define CV_STRIDE 20u
#define CV_KEY 18u
#define CV_MAX 16384u
#define CV_DEFAULT 40
#define CV_NATIVE_READ(a,c,d) (((s32 (*)(u32,s32,s32,s32))0x19b530)((a),0,(c),(d)))
#define CV_NATIVE_WRITE(a,c,d,v) (((void (*)(u32,s32,s32,s32,s32))0x19b620)((a),0,(c),(d),(v)))
static u8 cv_pending[4][CV_STRIDE];
static u32 cv_pending_n;
static const u8 *cv_song(s32 song)
{
    const u8 *id=0;
    for(u32 i=0;i<10 && !id;i++){id=chart_identity(song,i>=5,i%5);LOOP_PAD();}
    return id;
}
/* Native style class (0x268e70): styles 0,1 -> 0, 2,3 -> 1, 4,5 -> 2, others none. */
static u32 cv_class(unsigned long long style){return (u32)style<6?(u32)style>>1:3;}
static s32 cv_key(u8 *key,s32 song,u32 cls,s32 side)
{
    const u8 *id=cv_song(song);
    if(!id || (u32)side>1)return 0;
    pc_zero(key,CV_STRIDE);ps_copy(key,id,16);key[16]=(u8)cls;key[17]=cls?(u8)side:0;
    return 1;
}
static const u8 *cv_lookup(const u8 *key)
{
    const u8 *r=0;
    for(u32 i=0;i<cv_pending_n;i++){if(!pd_cmp(cv_pending[i],key,CV_KEY))r=cv_pending[i];LOOP_PAD();}
    return r?r:pd_lookup(MP_COVERS,CV_STRIDE,key,CV_KEY);
}
static void cv_flush(void)
{
    if(pg_busy())return;
    for(u32 i=0;i<cv_pending_n;i++){pd_store(MP_COVERS,CV_STRIDE,CV_KEY,CV_MAX,cv_pending[i]);LOOP_PAD();}
    cv_pending_n=0;
}
/* 0x19b530 for songs >= 99: a=save b=song c=style d=side. */
unsigned long long cv_read_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d)
{
    u8 key[CV_STRIDE];const u8 *r;u32 cls=cv_class(c);
    if(cls==2)return (unsigned long long)(long long)CV_NATIVE_READ((u32)a,(s32)c,(s32)d);
    if(cls>2 || !cv_key(key,(s32)b,cls,(s32)d))return CV_DEFAULT;
    cv_flush();
    if(!(r=cv_lookup(key)))return CV_DEFAULT;
    return (unsigned long long)(long long)(short)(r[18]|r[19]<<8);
}
/* 0x19b620 for songs >= 99: e=position. */
unsigned long long cv_write_call(unsigned long long a,unsigned long long b,unsigned long long c,unsigned long long d,
                                 unsigned long long e)
{
    u8 key[CV_STRIDE];const u8 *old;u32 cls=cv_class(c),i;s32 v=(short)e;
    if(v>320)v=320;if(v<16)v=16;
    if(cls==2){CV_NATIVE_WRITE((u32)a,(s32)c,(s32)d,v);return 0;}
    if(cls>2 || !cv_key(key,(s32)b,cls,(s32)d))return 0;
    cv_flush();
    if((old=cv_lookup(key)) && (short)(old[18]|old[19]<<8)==v)return 0;
    key[18]=(u8)v;key[19]=(u8)(v>>8);
    if(!pg_busy()){pd_store(MP_COVERS,CV_STRIDE,CV_KEY,CV_MAX,key);return 0;}
    for(i=0;i<cv_pending_n;i++){if(!pd_cmp(cv_pending[i],key,CV_KEY))break;LOOP_PAD();}
    if(i==4){for(i=1;i<4;i++){ps_copy(cv_pending[i-1],cv_pending[i],CV_STRIDE);LOOP_PAD();}i=3;}
    ps_copy(cv_pending[i],key,CV_STRIDE);if(i==cv_pending_n)cv_pending_n++;
    return 0;
}
/* Judge timing adjust: the native option value (signed byte *(0x7945b4)+0x97,
 * -50..50, set by the system options) is the base for every player, and
 * ReMOD's DETAIL item is each player's own adjustment on top of it. The game
 * shows and uses its value in 1/10 frame (shown /10 with %+.1f at 0x1bf454; its
 * timing check plays it as (v+10)*0.1 frame at 0x1e7c28), ReMOD in 1/20 frame
 * (0xf51d0 divides by 20), so the base counts twice in ReMOD's units: the same
 * number on both screens is the same timing.
 * The adjustments live in an optional MP_JUDGE section (entry: side, value,
 * JT_REL, spare); a missing side is 0. Entries without JT_REL come from the
 * build where the byte was 1P's value and the entry 2P's absolute value: they
 * read as value - base, so the timing that plays stays the same. ReMOD's DETAIL
 * item read (0xe0740) / write (0xe06b0), its per-play copy to 0xf7c00 /
 * 0xf7c04 (0xf511c) and its automatic adjust (0xf5434, accumulators made per
 * side by build_vdisc.py) call these (songdb.S jt_*_hook); none of them touch
 * the base. DP (one player on both sides, 0x7a3290) plays 1P's adjustment on
 * both sides. */
#ifndef MP_JUDGE
#define MP_JUDGE 8u
#endif
#define JT_STRIDE 4u
#define JT_REL 1u
#define JT_DP() (*(volatile u32 *)(unsigned long)0x7a3290u!=0)
#define JT_BLOCK(side) (((u32 (*)(u32))0xe05fcu)(side))
static u8 jt_pending[2][JT_STRIDE];
static u32 jt_pending_on;   /* bit per side */
static s32 jt_clamp(s32 v){return v>100?100:v<-100?-100:v;}
static s32 jt_base(void)
{
    s32 v=*(volatile signed char *)(unsigned long)(*(volatile u32 *)(unsigned long)0x7945b4u+0x97u);
    return jt_clamp(v*2);   /* 1/10 frame -> ReMOD's 1/20 (an older ReMOD wrote up to +-100 here: +-5 frames) */
}
static void jt_flush(void)
{
    if(!pg_busy())for(u32 s=0;s<2;s++){
        if(jt_pending_on>>s&1){pd_store(MP_JUDGE,JT_STRIDE,1,2,jt_pending[s]);jt_pending_on&=~(1u<<s);}
        LOOP_PAD();
    }
}
static s32 jt_value(u32 side)
{
    u8 key[1];const u8 *r;
    key[0]=(u8)side;jt_flush();
    r=jt_pending_on>>side&1?jt_pending[side]:pd_lookup(MP_JUDGE,JT_STRIDE,key,1);
    if(!r)return 0;
    return r[2]&JT_REL?jt_clamp((signed char)r[1]):jt_clamp((signed char)r[1]-jt_base());
}
static void jt_store(u32 side,s32 v)
{
    u8 e[JT_STRIDE]={0,0,JT_REL,0};
    e[0]=(u8)side;e[1]=(u8)jt_clamp(v);jt_flush();
    if(pg_busy()){ps_copy(jt_pending[side],e,JT_STRIDE);jt_pending_on|=1u<<side;}
    else pd_store(MP_JUDGE,JT_STRIDE,1,2,e);
}
/* After a load (the native byte is loaded too): turn entries of the older
 * build into adjustments now, before the base can be changed. */
static void jt_migrate(void)
{
    for(u32 s=0;s<2;s++){
        u8 key[1],e[JT_STRIDE];const u8 *r;
        key[0]=(u8)s;r=pd_lookup(MP_JUDGE,JT_STRIDE,key,1);
        if(r && !(r[2]&JT_REL)){
            e[0]=(u8)s;e[1]=(u8)jt_clamp((signed char)r[1]-jt_base());e[2]=JT_REL;e[3]=0;
            pd_store(MP_JUDGE,JT_STRIDE,1,2,e);
        }
        LOOP_PAD();
    }
}
/* 0xe0740: the DETAIL item value of side a0 (ReMOD range-checks it). */
s32 jt_read_call(u32 side){return jt_value(side&1);}
/* 0xe06b0: write of ReMOD's option block a0 (0xe05fc(side)), value a2. */
void jt_write_call(u32 block,u32 type,s32 v)
{
    (void)type;
    jt_store(block==JT_BLOCK(1),(signed char)v);
}
/* 0xf511c: the offsets ReMOD applies to each side this play. */
void jt_play_call(void)
{
    s32 b=jt_base(),a=jt_clamp(b+jt_value(0)),c=JT_DP()?a:jt_clamp(b+jt_value(1));
    *(volatile s32 *)(unsigned long)0xf7c00u=a;*(volatile s32 *)(unsigned long)0xf7c04u=c;
}
/* 0xf5434: side a0's automatic adjust moved its offset (0xf7c00+4*side) to v;
 * keep the base and store the rest as that player's adjustment. */
void jt_auto_call(u32 side,s32 v)
{
    side&=1;
    if(JT_DP()){
        *(volatile s32 *)(unsigned long)0xf7c00u=v;*(volatile s32 *)(unsigned long)0xf7c04u=v;
        jt_store(0,v-jt_base());jt_store(1,v-jt_base());return;
    }
    jt_store(side,v-jt_base());
}
static int pc_load_section(void *context,mp_u64 index,const mp_section *s)
{
    pc_job_t *j=context;(void)index;
    if(s->type==MP_NATIVE){
        if(s->version!=1 || s->stride!=1 || s->bytes!=CP_NATIVE_BYTES)return MP_UNSUPPORTED;
        j->native_seen=1;return MP_OK;
    }
    if(s->type==MP_CHARTS){
        if(s->version!=1 || s->stride!=sizeof(cp_record))return MP_UNSUPPORTED;
        if(s->bytes>PC_RECORD_BUDGET || s->count>PC_RECORD_BUDGET/sizeof(cp_record))return MP_LIMIT;
        j->count=(u32)s->count;j->charts_seen=1;
        j->records=j->count?malloc_((u32)s->bytes):0;
        return j->count && !j->records?MP_CALLBACK:MP_OK;
    }
    if(j->opaque_bytes>PC_OPAQUE_BUDGET-sizeof(pc_domain) || s->bytes>PC_OPAQUE_BUDGET-sizeof(pc_domain)-j->opaque_bytes)return MP_LIMIT;
    pc_domain *d=malloc_(sizeof *d);if(!d)return MP_CALLBACK;
    d->next=0;d->section=*s;d->data=s->bytes?malloc_((u32)s->bytes):0;
    if(s->bytes && !d->data){free_(d);return MP_CALLBACK;}
    *j->tail=d;j->tail=&d->next;j->opaque_bytes+=(u32)s->bytes+sizeof *d;return MP_OK;
}
static int pc_load_page(void *context,mp_u64 index,const mp_section *s,mp_u64 at,const void *p,mp_u32 n)
{
    pc_job_t *j=context;u8 *out;(void)index;
    if(s->type==MP_NATIVE)out=j->native;
    else if(s->type==MP_CHARTS)out=(u8 *)j->records;
    else {pc_domain *d=j->domains;while(d && d->section.type!=s->type){d=d->next;LOOP_PAD();}if(!d)return MP_CALLBACK;out=d->data;}
    ps_copy(out+(u32)at,p,n);return MP_OK;
}
/* Merge resident opaque domains with the three editable domains, by section
 * type. Unknown data and native source provenance never disappear on SAVE. */
static const u8 *pc_source_at(pc_job_t *j,mp_u64 index,mp_section *out)
{
    pc_domain *d=j->domains;u32 known=0;
    while(known<3 || d){
        u32 type=known==0?MP_METADATA:known==1?MP_CHARTS:known==2?MP_NATIVE:~0u;
        if(d && d->section.type<=type){
            if(d->section.type==type)known++;
            if(!index--){*out=d->section;return d->data;}d=d->next;
        }else {
            known++;
            if(!index--){
                pc_zero(out,sizeof *out);out->type=type;out->version=1;
                out->flags=type==MP_NATIVE?0:MP_MANDATORY;
                out->stride=type==MP_METADATA?0:type==MP_CHARTS?sizeof(cp_record):1;
                out->count=type==MP_METADATA?1:type==MP_CHARTS?j->count:CP_NATIVE_BYTES;
                out->bytes=type==MP_METADATA?sizeof(pc_name)-1:type==MP_CHARTS?(mp_u64)j->count*sizeof(cp_record):CP_NATIVE_BYTES;
                return type==MP_METADATA?pc_name:type==MP_CHARTS?(u8 *)j->records:j->native;
            }
        }
        LOOP_PAD();
    }
    return 0;
}
static int pc_source_describe(void *context,mp_u64 index,mp_section *s)
{
    pc_job_t *j=context;
    /* An empty chart section legitimately has a NULL data pointer. */
    pc_source_at(j,index,s);return index<j->input.sections?MP_OK:MP_CALLBACK;
}
static int pc_source_read(void *context,mp_u64 index,mp_u64 at,void *p,mp_u32 n)
{
    pc_job_t *j=context;mp_section s;const u8 *data=pc_source_at(j,index,&s);
    if(index>=j->input.sections || !data || at>s.bytes || n>s.bytes-at)return MP_CALLBACK;
    ps_copy(p,data+(u32)at,n);return MP_OK;
}
#ifdef SAVE_PROFILE
#define pc_make_job pc_make_job_observed
#endif
static s32 pc_make_job(s32 loading,s32 probe)
{
    u8 *a=ps_aggregate();
    if(!a || I32(a+16)!=CP_NATIVE_BYTES || !I32(a+4) || !ensure_saves())return 0;
    pc_job=pc_allocate(sizeof *pc_job);if(!pc_job)return 0;
    pc_zero(pc_job,sizeof *pc_job);
    pc_job->transaction=pc_allocate(mp_tx_bytes());pc_job->work=pc_allocate(sizeof(mp_work));
    pc_job->loading=loading;pc_job->probe=probe;pc_job->native=(u8 *)(unsigned long)(u32)I32(a+4);pc_job->tail=&pc_job->domains;
    if(!pc_job->transaction || !pc_job->work || ml_paths(&save_location,pc_path_a,pc_path_b) ||
       mp_mc_init(&pc_job->card,&pc_job->storage,&ps_ops,save_location.managed?save_location.port:0)){pc_job_free();return 0;}
    pc_job->source=(mp_source){pc_job,pc_source_describe,pc_source_read};
    pc_job->visitor=(mp_visitor){pc_job,pc_load_section,pc_load_page};
    if(!loading){
        pc_job->records=ps_snapshot;pc_job->count=ps_snapshot_n;pc_job->domains=pc_domains;
        pc_job->input.sections=3;pc_job->input.sequence=pc_sequence;
        for(pc_domain *d=pc_domains;d;d=d->next){if(d->section.type!=MP_METADATA)pc_job->input.sections++;LOOP_PAD();}
        ps_copy(pc_job->input.uuid,pc_selected?pc_uuid:(u8 *)(save_profile_config+2),16);
    }
    return 1;
}
#ifdef SAVE_PROFILE
#undef pc_make_job
static s32 pc_make_job(s32 loading,s32 probe)
{
    sp_u64 tick=sp_timer();sp_phase(SP_SETUP);
    s32 result=pc_make_job_observed(loading,probe);
    sp_cost(SP_SETUP,tick);sp_restore(tick);return result;
}
#endif
static s32 pc_start(s32 flags)
{
    pc_job_t *j=pc_job;
    return mp_tx_begin(j->transaction,&j->storage,pc_paths,
           flags?j->input.uuid:save_location.managed?save_location.uuid:0,flags,flags?&j->input:0,flags?&j->source:0,
           !flags && j->loading?&j->visitor:0,j->work);
}
static void pc_diagnostics(void)
{
    mp_u64 n=mp_tx_required_bytes(pc_job->transaction);
    save_diag.required_blocks=n>0xfffffc00u?~0u:((u32)n+1023)/1024;
    save_diag.recovered=mp_tx_recovered(pc_job->transaction);
    save_diag.skipped=mp_tx_skipped(pc_job->transaction);
}
#ifdef SAVE_PROFILE
#define pc_finish pc_finish_observed
#endif
static s32 pc_finish(s32 error)
{
    pc_job_t *j=pc_job;cp_record *records=j->records;u32 count=j->count;
    if(!error && j->loading && (!j->native_seen || !j->charts_seen))error=MP_UNSUPPORTED;
    if(!error && j->loading && !ps_prepare_retained(records,count,&ps_pending_base,&ps_pending_base_n,ps_pending_tracked))error=MP_CALLBACK;
    if(!error){
        const mp_info *info=mp_tx_info(j->transaction);
        save_diag.generation_lo=(u32)info->generation;save_diag.generation_hi=(u32)(info->generation>>32);
        if(j->loading){
            ps_apply_native(records,count,j->native);
            ps_load_start(ps_aggregate());for(s32 i=0;i<16;i++){ps_load_object(ps_aggregate(),i);LOOP_PAD();}ps_load_finish();
            pc_domains_free(pc_domains);pc_domains=j->domains;j->domains=0;
            jt_migrate();
        }
        ps_apply_native(records,count,0);ps_apply_imports(records,count);ps_baseline(j->native,records,count);
        if(ps_base)free_(ps_base);ps_base=ps_pending_base;ps_base_n=ps_pending_base_n;ps_pending_base=0;ps_pending_base_n=0;
        ps_copy(ps_native_tracked,ps_pending_tracked,124);ps_copy(pc_uuid,info->uuid,16);pc_sequence=info->sequence;pc_selected=1;
        ps_after_play=0;save_diag.records=count;save_diag.committed=save_diag.revision;
    }
    pc_job_free();pg_flush();cv_flush();jt_flush();if(ps_snapshot){free_(ps_snapshot);ps_snapshot=0;}ps_snapshot_n=0;ps_packed=0;
    if(ps_pending_base){free_(ps_pending_base);ps_pending_base=0;}ps_pending_base_n=0;
    save_diag.error=pc_error(error);save_diag.phase=0;ps_reset_native_io(save_diag.error);return 1;
}
#ifdef SAVE_PROFILE
#undef pc_finish
static s32 pc_finish(s32 error)
{
    sp_u64 tick=sp_timer();sp_phase(SP_PUBLISH);
    s32 result=pc_finish_observed(error);
    sp_cost(SP_PUBLISH,tick);sp_restore(tick);return result;
}
#endif
/* LOAD returns2 only when BOTH compact paths are absent. Corrupt or future
 * compact data must never silently downgrade to an older native/v1 save. */
static s32 pc_load(void)
{
    if(!pc_job){
        save_diag.detail=save_diag.error=save_diag.recovered=save_diag.skipped=0;save_diag.phase=2;
        if(!pc_make_job(1,0)){save_diag.error=7;save_diag.phase=0;ps_reset_native_io(7);return 1;}
        s32 r=pc_start(0);if(r)return pc_finish(r);
    }
    if(!mp_tx_step(pc_job->transaction))return 0;
    if(mp_tx_absent(pc_job->transaction)){
        if(save_location.managed){
            if(save_location.action==ML_IMPORT){pc_job_free();return 2;}
            /* New Profile is explicit for this fresh launcher session only.
             * Leave native freshly initialized objects alone; a later LOAD
             * must report missing data rather than retaining unsaved progress
             * and pretending that it was read from a card. */
            if(save_location.action==ML_CREATE && !pc_new_load_used && !pc_selected){
                pc_new_load_used=1;pc_job_free();save_diag.phase=save_diag.error=0;ps_reset_native_io(0);return 1;
            }
            return pc_finish(MP_MISSING);
        }
        pc_job_free();return 2;
    }
    pc_diagnostics();s32 error=mp_tx_error(pc_job->transaction);
    return pc_finish(error==MP_MISSING?MP_CORRUPT:error);
}
static s32 pc_write(void)
{
    s32 r;pc_job_t *j=pc_job;
    if(!j){
        save_diag.detail=save_diag.error=save_diag.recovered=save_diag.skipped=0;save_diag.phase=1;
        u8 *a=ps_aggregate();if(!a || I32(a+16)!=CP_NATIVE_BYTES || !I32(a+4))goto allocation_error;
        if(!ps_snapshot && !ps_collect(&ps_snapshot,&ps_snapshot_n))goto allocation_error;
        if(!ps_prepare_retained(ps_snapshot,ps_snapshot_n,&ps_pending_base,&ps_pending_base_n,ps_pending_tracked))goto allocation_error;
        ps_apply_native(ps_snapshot,ps_snapshot_n,(u8 *)(unsigned long)(u32)I32(ps_aggregate()+4));
        if(!pc_make_job(0,0))goto allocation_error;j=pc_job;
        if(pc_empty(j->input.uuid,16)){save_diag.detail=3;return pc_finish(MP_CONFLICT);}
        /* A new boot cannot overwrite an existing compact player's unseen
         * orphan/opaque data. LOAD establishes ownership first. */
        j->phase=pc_selected?1:0;r=pc_start(j->phase?(MP_TX_SAVE|(ps_auto?MP_TX_SKIP_SAME:0)):0);
        if(r)return pc_finish(r);save_diag.revision++;
    }
    if(!mp_tx_step(j->transaction))return 0;r=mp_tx_error(j->transaction);
    if((j->phase==0 || (j->phase==1 && !j->created)) && mp_tx_absent(j->transaction)){
        if(save_location.managed && save_location.action!=ML_CREATE && save_location.action!=ML_IMPORT)return pc_finish(MP_MISSING);
        j->created=1;j->phase=1;r=pc_start(MP_TX_SAVE|MP_TX_CREATE);return r?pc_finish(r):0;
    }
    if(j->phase==0){if(!r){save_diag.detail=2;r=MP_CONFLICT;}return pc_finish(r==MP_MISSING?MP_CORRUPT:r);}
    if(!r && j->created==1){j->created=2;r=pc_start(MP_TX_SAVE);return r?pc_finish(r):0;} /* Seed BOTH. */
    pc_diagnostics();return pc_finish(r);
allocation_error:
    if(ps_snapshot){free_(ps_snapshot);ps_snapshot=0;}ps_snapshot_n=0;
    if(ps_pending_base){free_(ps_pending_base);ps_pending_base=0;}ps_pending_base_n=0;
    save_diag.error=7;save_diag.phase=0;ps_reset_native_io(7);return 1;
}
static s32 pc_probe_begin(void)
{
    if(!pc_selected || !pc_make_job(0,1))return 0;
    if(pc_start(MP_TX_SAVE|MP_TX_SKIP_SAME|MP_TX_PROBE)){pc_job_free();return 0;}return 1;
}
static s32 pc_probe_step(void)
{
    if(!mp_tx_step(pc_job->transaction))return 0;
    s32 same=!mp_tx_error(pc_job->transaction) && mp_tx_skipped(pc_job->transaction);
    pc_job_free();return same?1:2;
}
