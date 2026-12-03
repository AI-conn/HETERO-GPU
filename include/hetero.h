#ifndef HETERO_H
#define HETERO_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HG_ABI 1
/* All functions return 0 on success except count, which returns >=0. Error buffers are caller-owned. */
typedef struct { char name[128], pci[32]; uint64_t total, free; } hg_device;
typedef struct {
 unsigned abi; const char *backend;
 int (*count)(char*,size_t);
 int (*info)(int,hg_device*,char*,size_t);
 int (*axpy)(int,const float*,const float*,float*,size_t,float,char*,size_t);
 int (*roundtrip)(int,const void*,void*,size_t,char*,size_t);
} hg_api;
typedef const hg_api* (*hg_get_api_fn)(void);
const hg_api* hg_get_api(void);
#ifdef __cplusplus
}
#endif
#endif
