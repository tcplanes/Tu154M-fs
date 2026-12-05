// GFX stream: NanoVG implementation from the MSFS 2024 SDK, compiled into the module (no NanoVG import exists: the SDK
// renders through the fsRender* imports). FONS_SCRATCH_BUF_SIZE as the Lua build (big glyphs must not abort stb_truetype).
#define FONS_SCRATCH_BUF_SIZE 4194304
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push, 0)
#endif
#if __has_include(<../src/MSFS/Render/nanovg.cpp>)
#include <../src/MSFS/Render/nanovg.cpp>
#else
#include "C:/MSFS 2024 SDK/WASM/src/MSFS/Render/nanovg.cpp"
#endif
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif
