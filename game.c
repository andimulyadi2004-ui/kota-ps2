#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <libpad.h>
#include <audsrv.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <math.h>
#include <stdlib.h>
extern unsigned char audsrv_irx[]; extern unsigned int size_audsrv_irx;

typedef struct { float x,y,z; } V;
typedef struct { V p[10]; int n; float d; u64 c; } F;
static F muka[3000]; static int jml;
static GSGLOBAL *gs;
static float cx,cy,cz,cyaw;
static char padBuf[256] __attribute__((aligned(64)));
static u64 warna(int r,int g,int b){ return GS_SETREG_RGBAQ(r,g,b,0x80,0); }

static V lihat(float x,float y,float z){
    float s=sinf(cyaw),c=cosf(cyaw),dx=x-cx,dz=z-cz,dy=y-cy;
    float maju=dx*s+dz*c, t=0.28f;
    V v={dx*c-dz*s, dy*cosf(t)+maju*sinf(t), maju*cosf(t)-dy*sinf(t)};
    return v;
}
/* potong poligon dengan bidang a*x+b*y+c*z>=d */
static int potong(V *in,int n,V *out,float a,float b,float c,float d){
    int i,m=0;
    for(i=0;i<n;i++){
        V p=in[i],q=in[(i+1)%n];
        float u=a*p.x+b*p.y+c*p.z-d, w=a*q.x+b*q.y+c*q.z-d;
        if(u>=0) out[m++]=p;
        if((u>=0)!=(w>=0)){ float t=u/(u-w); V r={p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t,p.z+(q.z-p.z)*t}; out[m++]=r; }
    }
    return m;
}
static void gambar(V *p,int n,u64 col){
    V a[12],b[12]; int i; float sx[12],sy[12];
    n=potong(p,n,a,0,0,1,0.5f); n=potong(a,n,b,1,0,.8f,0); n=potong(b,n,a,-1,0,.8f,0);
    n=potong(a,n,b,0,1,.65f,0); n=potong(b,n,a,0,-1,.65f,0);
    if(n<3) return;
    for(i=0;i<n;i++){ sx[i]=320+a[i].x*420/a[i].z; sy[i]=224-a[i].y*420/a[i].z; }
    for(i=1;i<n-1;i++) gsKit_prim_triangle(gs,sx[0],sy[0],sx[i],sy[i],sx[i+1],sy[i+1],1,col);
}
static void lantai(float x0,float z0,float x1,float z1,u64 col){
    V p[4]={lihat(x0,0,z0),lihat(x1,0,z0),lihat(x1,0,z1),lihat(x0,0,z1)};
    gambar(p,4,col);
}
/* kotak berputar: pusat (ox,oz), arah h, posisi lokal (lx,y,lz), ukuran w,t,p */
static void kotak(float ox,float oz,float h,float lx,float y,float lz,float w,float t,float p,int r,int g,int b){
    static const int s[5][4]={{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7},{4,5,6,7}};
    static const float terang[5]={.55f,.75f,.95f,.65f,1.1f};
    V k[8]; int i,j; float sn=sinf(h),cs=cosf(h);
    for(i=0;i<8;i++){
        float x=lx+((i%4==1||i%4==2)?w:-w)/2, z=lz+((i%4>1)?p:-p)/2;
        k[i]=lihat(ox+x*cs+z*sn, y+(i>3?t:0), oz-x*sn+z*cs);
    }
    for(i=0;i<5&&jml<3000;i++){
        F *f=&muka[jml]; V m={0,0,0},e,d,no; float l=terang[i];
        for(j=0;j<4;j++){ f->p[j]=k[s[i][j]]; m.x+=f->p[j].x/4; m.y+=f->p[j].y/4; m.z+=f->p[j].z/4; }
        e.x=f->p[1].x-f->p[0].x; e.y=f->p[1].y-f->p[0].y; e.z=f->p[1].z-f->p[0].z;
        d.x=f->p[3].x-f->p[0].x; d.y=f->p[3].y-f->p[0].y; d.z=f->p[3].z-f->p[0].z;
        no.x=e.y*d.z-e.z*d.y; no.y=e.z*d.x-e.x*d.z; no.z=e.x*d.y-e.y*d.x;
        /* buang sisi belakang: normal dibuat mengarah keluar dari pusat kotak */
        { V q={0,0,0}; for(j=0;j<8;j++){q.x+=k[j].x/8;q.y+=k[j].y/8;q.z+=k[j].z/8;}
          if(no.x*(m.x-q.x)+no.y*(m.y-q.y)+no.z*(m.z-q.z)<0){no.x=-no.x;no.y=-no.y;no.z=-no.z;} }
        if(no.x*m.x+no.y*m.y+no.z*m.z>=0) continue;
        f->n=4; f->d=m.x*m.x+m.y*m.y+m.z*m.z;
        f->c=warna((int)(r*l)>255?255:(int)(r*l),(int)(g*l)>255?255:(int)(g*l),(int)(b*l)>255?255:(int)(b*l));
        jml++;
    }
}
static int urut(const void *a,const void *b){ float x=((const F*)a)->d,y=((const F*)b)->d; return x<y?1:x>y?-1:0; }

#define BLOK 30.0f
static float tinggi(int i,int j){ return 6+(float)(abs(i*13+j*7)%5)*3; }
static int tabrak(float x,float z,float r){
    float lx=x-floorf(x/BLOK)*BLOK, lz=z-floorf(z/BLOK)*BLOK;
    if(fabsf(x)>140||fabsf(z)>140) return 1;
    return lx>8-r&&lx<22+r&&lz>8-r&&lz<22+r;
}

static short suara[2048];
static void audio(float mesin,int langkah,int klakson){
    static float f1,f2,fk; static int t,derau=1;
    int bebas=audsrv_available(),n=bebas/2,i;
    if(n>2048) n=2048;
    if(n<256) return;
    for(i=0;i<n;i++,t++){
        int v=0;
        derau=derau*1103515245+12345;
        if(mesin>0){ f1+=mesin/22050; if(f1>1)f1-=1; f2+=mesin*.502f/22050; if(f2>1)f2-=1;
            v+=(int)((f1-.5f)*5000+(f2-.5f)*4000)+((derau>>20)&511)-256; }
        if(langkah && t%8000<900) v+=(((derau>>16)&4095)-2048)*(900-t%8000)/450;
        if(klakson){ fk+=420.0f/22050; if(fk>1)fk-=1; v+=fk<.5f?6000:-6000; }
        suara[i]=v>32000?32000:v<-32000?-32000:v;
    }
    audsrv_play_audio((char*)suara,n*2);
}

int main(void){
    struct padButtonStatus pad; struct audsrv_fmt_t fmt;
    float px=3,pz=-6,ph=0, mx=3,mz=4,mh=0,v=0, jalan=0;
    int naik=0,lama=0,siap=0;
    SifInitRpc(0);
    sbv_patch_enable_lmb();
    SifLoadModule("rom0:SIO2MAN",0,NULL); SifLoadModule("rom0:PADMAN",0,NULL);
    SifLoadModule("rom0:LIBSD",0,NULL);
    SifExecModuleBuffer(audsrv_irx,size_audsrv_irx,0,NULL,NULL);
    padInit(0); padPortOpen(0,0,padBuf);
    if(audsrv_init()==0){ fmt.freq=22050; fmt.bits=16; fmt.channels=1; audsrv_set_format(&fmt); audsrv_set_volume(MAX_VOLUME); siap=1; }
    dmaKit_init(D_CTRL_RELE_OFF,D_CTRL_MFD_OFF,D_CTRL_STS_UNSPEC,D_CTRL_STD_OFF,D_CTRL_RCYC_8,1<<DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gs=gsKit_init_global(); gs->ZBuffering=GS_SETTING_OFF;
    gsKit_init_screen(gs); gsKit_mode_switch(gs,GS_ONESHOT);
    for(;;){
        float ax=0,ay=0,gas=0,dt=1.0f/60; int tekan=0,i,j,state=padGetState(0,0);
        static int analog=0;
        if(state==PAD_STATE_STABLE||state==PAD_STATE_FINDCTP1){
            if(!analog){ padSetMainMode(0,0,PAD_MMODE_DUALSHOCK,PAD_MMODE_LOCK); analog=1; }
            if(padRead(0,0,&pad)){
                tekan=0xffff^pad.btns;
                if((pad.mode>>4)==7){ ax=(pad.ljoy_h-128)/128.0f; ay=(pad.ljoy_v-128)/128.0f; }
                if(fabsf(ax)<.2f)ax=0; if(fabsf(ay)<.2f)ay=0;
                if(tekan&PAD_LEFT)ax=-1; if(tekan&PAD_RIGHT)ax=1;
                if(tekan&PAD_UP)ay=-1; if(tekan&PAD_DOWN)ay=1;
            }
        }
        if((tekan&PAD_TRIANGLE)&&!(lama&PAD_TRIANGLE)){
            if(!naik && hypotf(px-mx,pz-mz)<4) naik=1;
            else if(naik && fabsf(v)<2){
                float sx=mx-cosf(mh)*2.5f, sz=mz+sinf(mh)*2.5f;
                if(tabrak(sx,sz,.5f)){ sx=mx+cosf(mh)*2.5f; sz=mz-sinf(mh)*2.5f; }
                naik=0; v=0; px=sx; pz=sz; ph=mh;
            }
        }
        lama=tekan;
        if(naik){
            float nx,nz;
            gas=(tekan&(PAD_CROSS|PAD_R2))?1:(tekan&(PAD_SQUARE|PAD_L2))?-1:-ay;
            v+=gas*14*dt; v-=v*.5f*dt;
            mh+=ax*1.8f*dt*(v>6?1:v<-6?-1:v/6);
            nx=mx+sinf(mh)*v*dt; nz=mz+cosf(mh)*v*dt;
            if(tabrak(nx,nz,1.4f)) v*=-.3f; else { mx=nx; mz=nz; }
            px=mx; pz=mz; ph=mh;
        } else {
            ph+=ax*2.6f*dt;
            if(ay){ float s=((tekan&PAD_CROSS)?9:4)*-ay*dt, nx=px+sinf(ph)*s, nz=pz+cosf(ph)*s;
                if(!tabrak(nx,pz,.4f))px=nx; if(!tabrak(px,nz,.4f))pz=nz; jalan+=fabsf(s)*2.2f; }
            else jalan=0;
        }
        /* kamera halus di belakang */
        { float target=ph, d=target-cyaw; cyaw+=atan2f(sinf(d),cosf(d))*.08f; }
        cx=px-sinf(cyaw)*(naik?11:7); cz=pz-cosf(cyaw)*(naik?11:7); cy=naik?5:4;

        gsKit_clear(gs,warna(110,170,230));
        jml=0;
        lantai(-150,-150,150,150,warna(70,72,78));
        for(i=-5;i<5;i++) for(j=-5;j<5;j++){
            float x=i*BLOK,z=j*BLOK, dx=x+15-px, dz=z+15-pz;
            if(dx*dx+dz*dz>90*90) continue;
            lantai(x+6,z+6,x+24,z+24,warna(150,146,138));
            lantai(x-.2f,z+10,x+.2f,z+14,warna(240,210,80));
            lantai(x+10,z-.2f,x+14,z+.2f,warna(240,210,80));
        }
        for(i=-5;i<5;i++) for(j=-5;j<5;j++){
            float x=i*BLOK+15,z=j*BLOK+15,t=tinggi(i,j),dx=x-px,dz=z-pz; int k=abs(i*3+j)%4,y;
            static const int w[4][3]={{185,120,90},{200,188,165},{105,135,148},{140,142,150}};
            if(dx*dx+dz*dz>70*70) continue;
            for(y=0;y<t;y+=3){
                kotak(x,z,0,0,y,0,14,2,14,w[k][0],w[k][1],w[k][2]);
                kotak(x,z,0,0,y+2,0,14,1,14,40,70,100);
            }
            kotak(x,z,0,0,t,0,14.6f,.5f,14.6f,90,90,95);
        }
        /* mobil */
        kotak(mx,mz,mh,0,.45f,0,2.1f,.7f,4.4f,195,20,35);
        kotak(mx,mz,mh,0,1.15f,-.3f,1.7f,.65f,2.0f,40,60,85);
        kotak(mx,mz,mh,0,1.8f,-.3f,1.75f,.12f,1.7f,195,20,35);
        for(i=-1;i<=1;i+=2) for(j=-1;j<=1;j+=2) kotak(mx,mz,mh,i*1.05f,0,j*1.45f,.35f,.8f,.85f,25,25,28);
        if(!naik){
            float a=sinf(jalan)*.35f;
            for(i=-1;i<=1;i+=2){
                kotak(px,pz,ph,i*.2f,0,a*i,.3f,.9f,.34f,45,60,100);
                kotak(px,pz,ph,i*.52f,.95f,-a*i*.7f,.2f,.8f,.24f,215,165,125);
            }
            kotak(px,pz,ph,0,.9f,0,.8f,.95f,.42f,30,140,90);
            kotak(px,pz,ph,0,1.9f,0,.45f,.48f,.45f,215,165,125);
            kotak(px,pz,ph,0,2.38f,0,.5f,.14f,.5f,40,25,18);
        }
        qsort(muka,jml,sizeof(F),urut);
        for(i=0;i<jml;i++) gambar(muka[i].p,4,muka[i].c);
        if(siap) audio(naik?55+fabsf(v)*6:0, !naik&&ay!=0, naik&&(tekan&PAD_CIRCLE));
        gsKit_queue_exec(gs); gsKit_sync_flip(gs);
    }
    return 0;
}
