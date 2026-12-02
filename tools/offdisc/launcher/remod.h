/* Optional ReMOD image (launcher/remod.bin, written by megamix.py remod from the
 * player's own pnach). Bound AFTER the cold build or prepared-image restore, so it
 * is never part of a cache. vdisc*.txt names every deliberate overlap:
 *   remod 1 <remod_state> 12     runtime state words (ABI, active, colour word)
 *   K <va>                       both patch it: ReMOD's word wins
 *   X <va>                       ReMOD word not applied
 *   L <va> <expected> <new>      word inside the ReMOD image
 * All expected words are checked first; on any difference NOTHING is written. */
#define RM_FILE "launcher/remod.bin"
#define RM_LO 0xd0000u
#define RM_BYTES 0x30000u
#define RM_TINT 0xff000u
#define RM_MARKS 128
static const char *remod_error;
static int remod_marked(const u32 *v,int n,u32 va){while(n--)if(v[n]==va)return 1;return 0;}
static int remod_bind(void)
{
    int len=0,mlen=0,nk=0,nx=0,seen=0;u32 keep[RM_MARKS],skip[RM_MARKS],at=0;
    remod_error=0;
    if(fsize(RM_FILE)<=0)return 0;
    u8 *b=(u8 *)slurp(RM_FILE,&len);char *meta=slurp(runtime_txt(),&mlen),*p=meta,*l;
    u32 *h=(u32 *)b,n=0;
    remod_error="ReMOD file is damaged; run megamix.py remod again";
    if(!b || !meta || len<24 || h[0]!=0x31444d52 || h[1]!=1 || h[2]!=RM_LO || h[3]!=RM_BYTES)goto fail;
    n=h[4];
    if(n>4096 || (u32)len!=24+n*12+RM_BYTES || h[5]!=mm_crc(b+24,len-24))goto fail;
    u32 *text=h+6,*low=text+n*3;
    remod_error="ReMOD does not match this MEGAMIX runtime; rebuild MEGAMIX";
    /* 1st pass: marks and image words */
    while((l=line(&p))){
        char *q;u32 va;
        if((l[0]=='K' || l[0]=='X') && l[1]==' '){
            va=strtoul(l+2,0,16);
            if(l[0]=='K'){if(nk>=RM_MARKS)goto fail;keep[nk++]=va;}
            else {if(nx>=RM_MARKS)goto fail;skip[nx++]=va;}
        }else if(l[0]=='L' && l[1]==' '){
            va=strtoul(l+2,&q,16);u32 o=strtoul(q,&q,16),w=strtoul(q,&q,16);
            if((va&3) || va<RM_LO || va>=RM_LO+RM_BYTES || low[(va-RM_LO)/4]!=o){logf_("ReMOD: image word %x\n",va);goto fail;}
            low[(va-RM_LO)/4]=w;
        }else if(!strncmp(l,"remod ",6)){
            unsigned abi,bytes;char extra;
            if(seen++ || sscanf(l+6,"%u %x %u %c",&abi,&at,&bytes,&extra)!=3 || abi!=1 || bytes!=12)goto fail;
        }
    }
    long size=fsize(runtime_bin());
    if(seen!=1 || (at&3) || at<RES_LO || size<12 || at>RES_LO+(u32)size-12 || *W(at)!=1)goto fail;
    for(u32 i=0;i<n;i++){
        u32 va=text[i*3],o=text[i*3+1];
        if((va&3) || va<0x100000 || va>=RES_LO)goto fail;
        if(remod_marked(skip,nx,va) || remod_marked(keep,nk,va))continue;
        if(*W(va)!=o){logf_("ReMOD: %x is %08x, expected %08x\n",va,*W(va),o);goto fail;}
    }
    for(u32 i=0;i<n;i++)if(!remod_marked(skip,nx,text[i*3]))*W(text[i*3])=text[i*3+2];
    memcpy((void *)RM_LO,low,RM_BYTES);
    W(at)[2]=RM_TINT;W(at)[1]=1;
    logf_("ReMOD: %u words, image %x..%x\n",n,RM_LO,RM_LO+RM_BYTES);
    free(b);free(meta);remod_error=0;return 1;
fail:
    logf_("%s\n",remod_error);free(b);free(meta);return -1;
}
