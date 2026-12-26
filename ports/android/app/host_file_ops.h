#pragma once
#include <filesystem>
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cstring>
inline int portMkstemp(char* path) {
 if(_mktemp_s(path,std::strlen(path)+1)!=0)return -1;
 return _open(path,_O_RDWR|_O_CREAT|_O_EXCL|_O_BINARY|_O_NOINHERIT,_S_IREAD|_S_IWRITE);
}
inline int portReplace(const std::filesystem::path& from,const std::filesystem::path& to){
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?0:-1;
}
inline int portOpen(const std::filesystem::path& path,int flags,int mode){return _wopen(path.c_str(),flags|_O_NOINHERIT|_O_BINARY,mode);}
inline int portUnlink(const std::filesystem::path& path){return _wunlink(path.c_str());}
inline bool portLock(int fd){OVERLAPPED ov{};return LockFileEx(reinterpret_cast<HANDLE>(_get_osfhandle(fd)),LOCKFILE_EXCLUSIVE_LOCK,0,MAXDWORD,MAXDWORD,&ov)!=0;}
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
inline int portMkstemp(char* path){return mkstemp(path);}
inline int portReplace(const std::filesystem::path& from,const std::filesystem::path& to){return std::rename(from.c_str(),to.c_str());}
inline int portOpen(const std::filesystem::path& path,int flags,int mode){return open(path.c_str(),flags|O_CLOEXEC,mode);}
inline int portUnlink(const std::filesystem::path& path){return unlink(path.c_str());}
inline bool portLock(int fd){return flock(fd,LOCK_EX)==0;}
#endif
