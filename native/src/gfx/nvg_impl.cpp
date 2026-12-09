#define FONS_SCRATCH_BUF_SIZE 4194304
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push, 0)
#endif
#if defined(_MSFS_WASM)
#define fsRenderCreate t154_rd_Create
#define fsRenderCreateTexture t154_rd_CreateTexture
#define fsRenderDeleteTexture t154_rd_DeleteTexture
#define fsRenderUpdateTexture t154_rd_UpdateTexture
#define fsRenderGetTextureSize t154_rd_GetTextureSize
#define fsRenderViewport t154_rd_Viewport
#define fsRenderCancel t154_rd_Cancel
#define fsRenderFlush t154_rd_Flush
#define fsRenderFill t154_rd_Fill
#define fsRenderStroke t154_rd_Stroke
#define fsRenderTriangles t154_rd_Triangles
#define fsRenderClearStencil t154_rd_ClearStencil
#define fsRenderDelete t154_rd_Delete
#endif
#if __has_include(<../src/MSFS/Render/nanovg.cpp>)
#include <../src/MSFS/Render/nanovg.cpp>
#else
#include "C:/MSFS 2024 SDK/WASM/src/MSFS/Render/nanovg.cpp"
#endif
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif
