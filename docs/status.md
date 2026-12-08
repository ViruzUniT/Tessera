# Status

Where the project stands now. Milestones: `docs/roadmap.md`. Update this file whenever a step is completed.

## Current milestone: M1 — Frame ownership and clear color

M0 is complete (2026-11-17).

### Done

- 2026-11-19: `RHI` split into `Device` (device, queue, fence, command list, SRV heap, triangle) and `Swapchain` (back buffers, own RTV heap, tearing check, one-call resize); the device owns its swapchains.
- 2026-11-20: `Renderer` owns device, swapchain and ImGui and runs begin/end frame and resize; `Window` only pumps messages and flags resizes; Sandbox drives the loop and draws the ImGui panel.
- 2026-12-08: Frames in flight: `Device` has one command allocator and fence value per frame slot (device-level counter); `BeginFrame` waits only for the slot being reused; submit order is close → execute → present → signal; `~Renderer` waits for the GPU to go idle.

### Next steps

1. Move content out of the engine: triangle geometry and PSO choice go to Sandbox through the renderer API; the ImGui panel goes to Sandbox.
2. Remove the unused second `Shader` in `rhi_dx12/shader.h`.

## Current state

- Win32 window; DX12 device, queue, swapchain, fence; one hard-coded triangle.
- ImGui (docking, multi-viewport) with an example panel, DX12 binding in `renderer/imgui.*`.
- Offline shader build: HLSL → DXIL with pinned DXC (`.tools/dxc/`, SHA-256 checked), currently driven by Sandbox's premake file.
- Build workflow is premake-only: `premake5 gen|build|run|compdb|clean` (`premake/actions.lua`), DXC bootstrap in `premake/dxc.lua`. `premake5 run` also writes all output to `run.log`.
- ASan + UBSan instrument both projects in DEBUG and STAGING (Clang/GCC); RELEASE has none.
- CI builds DEBUG and RELEASE on pull requests.
- `Renderer` (created by the app) owns `Device`, a borrowed `Swapchain*` and ImGui; Sandbox runs the loop (poll → resize → begin → panel → end); two frames in flight (CPU/GPU overlap not yet measured).

## Decisions

- 2026-12-07: Frames in flight are indexed by a device-level frame counter, not the swapchain's back-buffer index: allocators and fence values belong to the device, which serves several windows (and ImGui viewports).
- 2026-12-07: Functions that return a value or an error use `Result<T>` (`core/error.h`): `return err;` is the failure path, and a success value must be exactly `T` (no implicit conversions, so `return hr;` into `Result<uint64_t>` doesn't compile).
- 2026-11-17: Engine renamed **Tessera**; Sandbox keeps its name.
- 2026-11-17: Scripting language is **Luau**.
- 2026-11-20: ImGui is part of the library and always compiled in, in every config; apps use it or not, and the editor needs it. No `dev_ui` module, `TESSERA_DEV_UI` define or guards. Replaces the optional `dev_ui` module (DEBUG/STAGING, later opt-in) from 2026-11-17.
- 2026-11-17: App model is a library core plus an optional `Application` layer.
- 2026-11-17: Vulkan bring-up (M4) comes before the pipeline work (M5) and features (M6) to validate the RHI early.
- 2026-11-17: Tessera is **3D-only**; no 2D renderer.
- 2026-11-17: The graphics pipeline gets its own milestone (M5) after Vulkan, so its design fits both backends.
- 2026-11-17: Backend is selected at renderer creation; backend differences are exposed through a capability query.
- 2026-11-17: Sanitizers run in DEBUG and STAGING (STAGING catches bugs that only appear with optimizations), not RELEASE.
- Root-signature serialization blobs are temporary; no RHI storage unless diagnostics or reflection need them later.

## Known issues

- `core/DXDebugLayer.h` includes DX12/DXGI headers, and Sandbox calls it directly (fixed in M2).
- `renderer/imgui.h` includes `rhi_dx12/device.h`; `platform/window.cpp` still calls ImGui's Win32 message handler directly (moves behind a window message hook; M1/M2).
- `pch.h` pulls `windows.h`, ImGui and the ImGui DX12/Win32 backends into every file (M2).
- UBSan reports "upcast of misaligned address … for type `ID3D12Resource`" once when ImGui creates a platform window. Cause: `vendor/imgui/backends/imgui_impl_dx12.cpp:1166` passes an uninitialized local to `IID_PPV_ARGS`. It's harmless in practice (the value is overwritten right after) and lives in vendor code. Options: ignore it, exclude `vendor/imgui` from UBSan, or report it upstream.
