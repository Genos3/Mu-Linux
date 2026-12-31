#pragma once
#include "Gfx.h"

// OpenGL device layer: RenderState holds CPU state; these functions apply it.
namespace GfxDevice {
void Reset();
void ApplyCap(Gfx::Cap cap, bool on);
void ApplyBlend(Gfx::Factor source, Gfx::Factor destination);
void ApplyDepthFunc(Gfx::Compare function);
void ApplyDepthMask(bool write);
void ApplyTexture(Gfx::Texture texture);
void ApplyViewport(int x, int y, int width, int height);
void ClearColor(float r, float g, float b, float a);
void Clear(unsigned clearMask);
void Flush();
void ClearErrors();
void PostProcess(bool antialias, float sharpen);
bool SupportsShadowMaps();
void ShadowScene(bool begin, const float* focus, float strength);
void ShadowCasting(bool enabled);
void Atmosphere(int mode, const float* color, float density, float start);
void ReadPixelsRGB(int x, int y, int width, int height, void* out);
int MaxTextureSize();
void MaxViewportDims(int out[2]);
const char* GetDeviceInfo(Gfx::DeviceInfo info);
Gfx::Texture CreateTexture();
void DeleteTexture(Gfx::Texture texture);
void TexImage2D(int components, int width, int height, Gfx::Format format, const void* pixels);
void TexSubImage2D(int x, int y, int width, int height, Gfx::Format format, const void* pixels);
void TexParameter(Gfx::TexParam parameter, Gfx::TexValue value);
void TexBorderColor(const float rgba[4]);
void SetUnpackAlignment(int alignment);
int UnpackAlignment();
}
