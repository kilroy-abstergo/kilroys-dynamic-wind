// Linux-only fixture for the ASCII profile subset used here. Never add to a Windows include path.
#pragma once
#ifdef _WIN32
#error Use the Windows SDK on Windows
#endif
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <strings.h>
#include <map>
#include <unistd.h>
#include <shared_mutex>
#define __cdecl
using SRWLOCK=std::shared_mutex;
#define SRWLOCK_INIT {}
inline void AcquireSRWLockShared(SRWLOCK* l){l->lock_shared();}
inline void ReleaseSRWLockShared(SRWLOCK* l){l->unlock_shared();}
inline void AcquireSRWLockExclusive(SRWLOCK* l){l->lock();}
inline void ReleaseSRWLockExclusive(SRWLOCK* l){l->unlock();}
using ULONGLONG=unsigned long long;
#define _wcsicmp wcscasecmp
#define _strnicmp strncasecmp
#define swprintf_s(buf,...) swprintf(buf,std::size(buf),__VA_ARGS__)
enum {VK_F1=112,VK_F2,VK_F3,VK_F4=115,VK_F7=118,VK_F8,VK_F9,VK_F10,VK_F11,VK_PRIOR=33,VK_NEXT,VK_END,VK_HOME,
      VK_LEFT,VK_UP,VK_RIGHT,VK_DOWN,VK_INSERT=45,VK_DELETE,FALSE=0,INVALID_FILE_ATTRIBUTES=-1,
      ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3,MOVEFILE_REPLACE_EXISTING=1,MOVEFILE_WRITE_THROUGH=8};
inline int GetCurrentProcessId(){return getpid();}
inline int GetFileAttributesW(const char* path){return std::filesystem::exists(path)?0:-1;}
inline int GetLastError(){return ERROR_FILE_NOT_FOUND;}
inline bool CopyFileW(const char* p,const char* q,int){return std::filesystem::copy_file(p,q,std::filesystem::copy_options::overwrite_existing);}
inline bool MoveFileExW(const char* p,const char* q,int){return std::rename(p,q)==0;}
inline bool DeleteFileW(const char* p){return std::remove(p)==0;}
using Profile=std::map<std::wstring,std::map<std::wstring,std::wstring>>;
inline Profile profile(const char* path){
    std::wifstream in(path);
    Profile rows;
    std::wstring group,line;
    while(std::getline(in,line)){
        if(!line.empty()&&line.back()==L'\r')line.pop_back();
        if(line.empty()||line.front()==L';')continue;
        if(line.front()==L'['&&line.back()==L']')group=line.substr(1,line.size()-2);
        else if(auto p=line.find(L'=');p!=line.npos)rows[group][line.substr(0,p)]=line.substr(p+1);
    }
    return rows;
}
inline unsigned GetPrivateProfileStringW(const wchar_t* g,const wchar_t* k,const wchar_t* fallback,
                                         wchar_t* out,unsigned n,const char* path){
    auto section=profile(path)[g];
    std::wstring v=section.count(k)?section.at(k):fallback;
    auto size=v.copy(out,n-1);out[size]=0;return unsigned(size);
}
inline bool WritePrivateProfileStringW(const wchar_t* g,const wchar_t* k,const wchar_t* value,const char* path){
    if(!g)return true;
    auto rows=profile(path);rows[g][k]=value;
    std::wofstream out(path);
    for(auto& [name,values]:rows){
        out<<L"["<<name<<L"]\n";
        for(auto& [key,v]:values)out<<key<<L"="<<v<<L"\n";
    }
    return bool(out.flush());
}
// No loader. CMM is provided by the test harness only.
using HMODULE=void*;
inline bool GetModuleHandleExW(unsigned,const wchar_t*,HMODULE*){return false;}
inline void* GetProcAddress(HMODULE,const char*){return nullptr;}
inline void FreeLibrary(HMODULE){}
