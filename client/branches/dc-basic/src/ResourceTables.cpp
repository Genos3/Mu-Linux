// Sin PCH: gestión de páginas Win32/POSIX sin dependencias del renderer.
#include "ResourceTables.h"
#include "ResourceLimits.h"
#include "ModelTypes.h"
#include <cstring>
#include <cstdio>
#include <stdlib.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#elif !defined(__DREAMCAST__)
#include <sys/mman.h>
#include <unistd.h>
#endif
namespace ResourceTables {
namespace {
class Table {
    char* data=nullptr;
    size_t stride,count=0,committed=0,reserved=0,page=0;
    // Los índices BMD/OBJECT son short con signo; preservar su ABI. No hay
    // cupos arbitrarios adicionales (antes 512 modelos /1024 texturas).
    static constexpr size_t addressable=size_t(SHRT_MAX)+1;
    size_t Align(size_t value) const { return (value+page-1)/page*page; }
public:
    explicit Table(size_t slotStride):stride(slotStride) {
#ifdef _WIN32
        SYSTEM_INFO info;GetSystemInfo(&info);page=info.dwPageSize;
#elif defined(__DREAMCAST__)
        page=4096;
#else
        page=size_t(sysconf(_SC_PAGESIZE));
#endif
        reserved=Align(addressable*stride);
#ifdef _WIN32
        data=(char*)VirtualAlloc(nullptr,reserved,MEM_RESERVE,PAGE_NOACCESS);
#elif defined(__DREAMCAST__)
        data=(char*)malloc(reserved);
#else
        data=(char*)mmap(nullptr,reserved,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(data==MAP_FAILED) data=nullptr;
#endif
        if(!data) { fprintf(stderr, "ResourceTables: VirtualAlloc failed\n"); abort(); }
    }
    ~Table() {
#ifdef _WIN32
        VirtualFree(data,0,MEM_RELEASE);
#elif defined(__DREAMCAST__)
        free(data);
#else
        munmap(data,reserved);
#endif
    }
    void Ensure(size_t requested) {
        if(requested>addressable) { fprintf(stderr, "ResourceTables: index out of range\n"); abort(); }
        if(requested<=count) return;
        size_t next=count?count*2:requested;
        if(next<requested) next=requested;if(next>addressable) next=addressable;
        const size_t bytes=Align(next*stride);
        if(bytes>committed) {
#ifdef _WIN32
            if(!VirtualAlloc(data+committed,bytes-committed,MEM_COMMIT,PAGE_READWRITE)) { fprintf(stderr, "ResourceTables: commit failed\n"); abort(); }
#elif defined(__DREAMCAST__)
            (void)bytes;   // memoria ya reservada en bloque
#else
            if(mprotect(data+committed,bytes-committed,PROT_READ|PROT_WRITE)) { fprintf(stderr, "ResourceTables: mprotect failed\n"); abort(); }
#endif
            committed=bytes;
        }
        count=next;
    }
    size_t Count() const { return count; }
    char* Base() { return data; }
    void Reset() { memset(data,0,count*stride); }
};
Table& Models() { static Table table(sizeof(BMD));return table; }
Table& Textures() { static Table table(sizeof(void*)==4?0x38:0x40);return table; }
}
void EnsureModels(size_t count) { Models().Ensure(count); }
void EnsureTextures(size_t count) { Textures().Ensure(count); }
size_t ModelCount() { return Models().Count(); }
size_t TextureCount() { return Textures().Count(); }
void* ModelBase() { EnsureModels(MODEL_MAX_VANILLA);return Models().Base(); }
char* TextureBase() { EnsureTextures(BITMAP_MAX_VANILLA);return Textures().Base(); }
void ResetModels() { ModelBase();Models().Reset(); }
}
