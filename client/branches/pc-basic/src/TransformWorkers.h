#pragma once
#include <cstddef>

// Port-only worker-thread pool removed. Plain sequential execution produces
// the same math results on the calling thread.
namespace TransformWorkers {
struct Team {
    using Work = void (*)(void*, size_t, size_t);
    unsigned Workers() const { return 0; }
    void Run(size_t size, void* context, Work work) { if (work) work(context, 0, size); }
};
inline Team& SharedTeam() { static Team team; return team; }
}
