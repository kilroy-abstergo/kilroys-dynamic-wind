#include <windows.h>
#include "valley_resource.hpp"

namespace kilroy::valley::resource {
bool load(Atlas& target){
    HMODULE module=nullptr;
    static const wchar_t anchor[]=L"KDW Valley";
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,anchor,&module))return false;
    const auto info=FindResourceW(module,MAKEINTRESOURCEW(351),MAKEINTRESOURCEW(10));
    if(!info || SizeofResource(module,info)!=bytes)return false;
    const auto data=LoadResource(module,info);
    return data && decode(target,static_cast<const unsigned char*>(LockResource(data)),bytes);
}
}
