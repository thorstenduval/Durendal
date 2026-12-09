// Smaller interfaces: IHeap, ITAPI, ILicense, IDBMgr stubs.
#include "Brew/Runtime.hpp"
#include "Brew/Services.hpp"

namespace durendal {

void InstallMisc(Runtime& rt) {
    Runtime* R = &rt;
    rt.RegisterClass(0x01001002 /*AEECLSID_HEAP*/, [R] {
        auto o = std::make_shared<Object>(*R, "IHeap");
        o->On("Malloc", [R](Args& a) { uint32_t p = R->Malloc(a.u(1)); return p; });
        o->On("Realloc", [R](Args& a) { return R->heap().Realloc(a.u(1), a.u(2), R->cpu()); });
        o->On("Free", [R](Args& a) { R->Free(a.u(1)); return 0u; });
        o->On("StrDup", [R](Args& a) { return R->AllocCString(a.str(1)); });
        o->On("CheckAvail", [R](Args& a) { return (uint32_t)(R->heap().largest_free() >= a.u(1)); });
        o->On("GetMemStats", [R](Args& a) { if (a.u(1)) R->WriteU32(a.u(1), R->heap().total()); if (a.u(2)) R->WriteU32(a.u(2), R->heap().largest_free()); return R->heap().free_bytes(); });
        return o;
    });
    rt.RegisterClass(0x01001007 /*AEECLSID_TAPI*/, [R] {
        auto o = std::make_shared<Object>(*R, "ITAPI");
        o->On("GetStatus", [R](Args& a) { std::vector<uint8_t> z(32, 0); if (a.u(1)) R->WriteBytes(a.u(1), z.data(), z.size()); return (uint32_t)SUCCESS; });
        o->On("SetMask", [](Args&) { return 0u; });
        return o;
    });
}

} // namespace durendal
