#include "hetero.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
static int count(char*,size_t){return 2;}
static int info(int i,hg_device*d,char*,size_t){snprintf(d->name,sizeof(d->name),"SIMULATED GPU %d",i); d->pci[0]=0;d->total=(i?4ULL:20ULL)<<30;d->free=d->total;return 0;}
static int axpy(int i,const float*x,const float*y,float*out,size_t n,float a,char*e,size_t c){if(i==0&&getenv("HG_MOCK_FAIL")){snprintf(e,c,"injected failure");return -1;}for(size_t j=0;j<n;j++)out[j]=a*x[j]+y[j];return 0;}
static int copy(int,const void*in,void*out,size_t n,char*,size_t){memcpy(out,in,n);return 0;}
static const hg_api api={HG_ABI,"mock",count,info,axpy,copy};
extern "C" const hg_api* hg_get_api(){return &api;}
