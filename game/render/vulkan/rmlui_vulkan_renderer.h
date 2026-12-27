#pragma once
#include "ui/game/dialog_assets.h"
#include "vulkan_render_device.h"
#include <filesystem>
#include <functional>
#include <memory>
namespace Rml { class RenderInterface; }
namespace pal4::vulkan {
// Requires a running librw Vulkan engine, an active RenderDevice frame during
// Rml rendering, and destruction before the engine/backend is shut down.
std::unique_ptr<Rml::RenderInterface> CreateRmlVulkanRenderer(
    Host&, portable::RenderDevice&, const std::filesystem::path&, const std::filesystem::path&, portable::UiReader);
#ifdef PAL4_RGDS_STATIC_MESH
void DrawRmlGroup(Rml::RenderInterface&,const std::function<void()>&);
#endif
void SetRmlVulkanLogicalSize(Rml::RenderInterface&,int width,int height);
}
