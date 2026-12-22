#pragma once
// Is this address a live slot of GUObjectArray? UE4SS's UObject::IsReal walks the whole object array (about 3 ms with the Zone
// loaded), so a caller that asks every tick must use this instead: the memory is checked first, then the object's own slot.
#include <Unreal/UObjectArray.hpp>
#include <Unreal/UObject.hpp>
#include <Windows.h>

namespace s2nreal
{
    inline bool real_fast(void* p)
    {
        auto a = reinterpret_cast<uintptr_t>(p);
        if (a < 0x10000 || (a & 7)) return false;
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        if (!(mi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return false;
        if (a + 0x40 > reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize) return false;
        int32_t i = static_cast<RC::Unreal::UObject*>(p)->GetInternalIndex();
        if (i < 0 || i >= RC::Unreal::FUObjectArray::GetNumElements()) return false;
        RC::Unreal::FUObjectItem* it = RC::Unreal::FUObjectArray::IndexToObject(i);
        return it && it->GetUObject() == p;
    }
}
