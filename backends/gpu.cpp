#include "hetero.h"
#include <cstdio>
#include <cstring>
#ifdef HG_HIP
#include <hip/hip_runtime.h>
#define RT(x) hip##x
#define NAME "hip"
#define PROP hipDeviceProp_t
#else
#include <cuda_runtime.h>
#define RT(x) cuda##x
#define NAME "cuda"
#define PROP cudaDeviceProp
#endif
#define CHECK(x) do { auto rc=(x); if(rc!=RT(Success)){snprintf(err,cap,"%s: %s",#x,RT(GetErrorString)(rc)); return -1;} } while(0)
static void copy_str(char* dst,size_t cap,const char* src){
 if(!cap) return; size_t i=0;
 for(; i+1<cap && src && src[i]; ++i) dst[i]=src[i];
 dst[i]=0;
}
struct Allocation { void* p=nullptr; ~Allocation(){if(p) RT(Free)(p);} };
struct Stream { RT(Stream_t) s=nullptr; ~Stream(){if(s){RT(StreamSynchronize)(s); RT(StreamDestroy)(s);}} };
static int count(char* err,size_t cap){int n=0; CHECK(RT(GetDeviceCount)(&n)); return n;}
static int info(int id,hg_device* d,char* err,size_t cap){
 CHECK(RT(SetDevice)(id)); PROP p{}; CHECK(RT(GetDeviceProperties)(&p,id));
 copy_str(d->name,sizeof(d->name),p.name); CHECK(RT(DeviceGetPCIBusId)(d->pci,sizeof(d->pci),id));
 size_t f=0,t=0; CHECK(RT(MemGetInfo)(&f,&t)); d->free=f; d->total=t; return 0;
}
__global__ void kernel(const float* x,float* y,size_t n,float a){size_t i=blockIdx.x*(size_t)blockDim.x+threadIdx.x; if(i<n) y[i]=a*x[i]+y[i];}
static int axpy(int id,const float* x,const float* y,float* out,size_t n,float a,char* err,size_t cap){
 if(!n)return 0; if(n>SIZE_MAX/sizeof(float)||n>268435456ULL){snprintf(err,cap,"chunk too large");return -1;}
 CHECK(RT(SetDevice)(id)); Allocation X,Y; Stream s; size_t b=n*sizeof(float);
 CHECK(RT(StreamCreateWithFlags)(&s.s,RT(StreamNonBlocking))); CHECK(RT(Malloc)(&X.p,b)); CHECK(RT(Malloc)(&Y.p,b));
 CHECK(RT(MemcpyAsync)(X.p,x,b,RT(MemcpyHostToDevice),s.s)); CHECK(RT(MemcpyAsync)(Y.p,y,b,RT(MemcpyHostToDevice),s.s));
 kernel<<<(unsigned)((n+255)/256),256,0,s.s>>>((const float*)X.p,(float*)Y.p,n,a);
 CHECK(RT(GetLastError)()); CHECK(RT(MemcpyAsync)(out,Y.p,b,RT(MemcpyDeviceToHost),s.s)); CHECK(RT(StreamSynchronize)(s.s)); return 0;
}
static int roundtrip(int id,const void* in,void* out,size_t n,char* err,size_t cap){
 if(!n)return 0; CHECK(RT(SetDevice)(id)); Allocation p; CHECK(RT(Malloc)(&p.p,n));
 CHECK(RT(Memcpy)(p.p,in,n,RT(MemcpyHostToDevice))); CHECK(RT(Memcpy)(out,p.p,n,RT(MemcpyDeviceToHost))); return 0;
}
static const hg_api api={HG_ABI,NAME,count,info,axpy,roundtrip};
extern "C" const hg_api* hg_get_api(){return &api;}
