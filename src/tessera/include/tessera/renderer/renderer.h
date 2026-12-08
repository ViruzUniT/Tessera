#pragma once
#include <tessera/pch.h>
#include <tessera/platform/window.h>

namespace Tessera {
class Device;
struct DearImGui;
struct Swapchain;

struct Renderer {
  [[nodiscard]] static Error Create(Ref<Renderer>& renderer, Window& window);
  ~Renderer();
  Ref<Device> device;
  Scope<DearImGui> imgui;
  Swapchain* swapchain;
  Vec2Rounded dimensions;

  [[nodiscard]] Error BeginFrame();
  [[nodiscard]] Error EndFrame();
  [[nodiscard]] Error Resize(Vec2Rounded dimensions);

 private:
  Renderer(Window& window, Error& err);
};
}  // namespace Tessera
