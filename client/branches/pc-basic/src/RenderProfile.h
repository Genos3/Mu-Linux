#pragma once
#include <cstddef>
#include <cstdint>

// No-op stubs: the R1 CPU/GPU profiler was a port-only addition and has been
// removed. Call sites stay intact until their scopes are deleted.
namespace RenderProfile {
enum class Pass { Simulation, Prepare, Restore, Terrain, Objects, Characters, Effects, UI, Scene, Other, Swap, Wait, Count };
enum class State { Blend, Depth, Texture, Program, Count };
enum class TextWork { Measure, Raster, Compose, Upload, Draw, Total, Count };
enum class InterpolationWork { Capture, Apply, Restore, Count };
constexpr size_t PassCount = static_cast<size_t>(Pass::Count);
constexpr size_t StateCount = static_cast<size_t>(State::Count);

inline bool active = false;
inline void Toggle() {}
inline void RestartCapture() {}
inline bool Requested() { return false; }
inline const char* Summary() { return ""; }
inline void ResetContext() {}
inline void Configuration(int, int, int, bool, bool, bool = false, bool = true, bool = false, bool = false) {}
inline void TextString(bool) {}
inline void ForgetTexture(unsigned) {}
inline void BufferUpload(unsigned long long, unsigned long long = 0) {}
inline void Draw(unsigned long long, unsigned long long = 1) {}
inline void Change(State) {}
inline void Legacy() {}

struct Frame { Frame(bool, int) {} };
struct Scope { explicit Scope(Pass) {} };
struct TextScope { explicit TextScope(TextWork) {} };
struct InterpolationScope { explicit InterpolationScope(InterpolationWork) {} };
}

namespace RenderProfileGL {
inline void ObserveProgram(unsigned) {}
inline void ObserveTexture(unsigned, unsigned) {}
}
