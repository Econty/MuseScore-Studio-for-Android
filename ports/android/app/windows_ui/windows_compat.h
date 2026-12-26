#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <io.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <algorithm>
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#ifndef O_BINARY
#define O_BINARY _O_BINARY
#endif
#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS extern "C" {
#define __END_DECLS }
#endif
#ifndef __INTRODUCED_IN
#define __INTRODUCED_IN(...)
#define __INTRODUCED_IN_32(...)
#define __INTRODUCED_IN_64(...)
#define __DEPRECATED_IN(...)
#define __REMOVED_IN(...)
#endif
#define __BIONIC_AVAILABILITY_GUARD(api) 1
#define _Nullable
#define _Nonnull
#define _Null_unspecified
#define SDL_MAIN_HANDLED
#define EFD_CLOEXEC 0
#define EFD_NONBLOCK 0
inline constexpr int host_frame_fd=0x3f000001;
inline std::atomic<uint64_t> host_frame_count{0};
inline int host_eventfd(unsigned initial,int){host_frame_count=initial;return host_frame_fd;}
inline bool host_event_ready(int fd){return fd==host_frame_fd && host_frame_count.load()!=0;}
inline int host_read(int fd,void* data,unsigned size){
 if(fd!=host_frame_fd)return _read(fd,data,size);
 if(size!=8)return -1;
 uint64_t n=host_frame_count.exchange(0); if(!n)return -1;
 std::memcpy(data,&n,8);return 8;
}
inline int host_write(int fd,const void* data,unsigned size){
 if(fd!=host_frame_fd)return _write(fd,data,size);
 if(size!=8)return -1;
 uint64_t n;std::memcpy(&n,data,8);host_frame_count.fetch_add(n);return 8;
}
inline int host_close(int fd){return fd==host_frame_fd?0:_close(fd);}
inline int host_mkstemp(char* path){
 if(_mktemp_s(path,std::strlen(path)+1)!=0)return -1;
 return _open(path,_O_RDWR|_O_CREAT|_O_EXCL|_O_BINARY|_O_NOINHERIT,_S_IREAD|_S_IWRITE);
}
