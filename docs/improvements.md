# Improvements

Things that work but aren't production quality yet, or have a better approach. Nothing here blocks progress. The milestones in `docs/roadmap.md` are the plan; this list is "fix when you're in the area, or when it starts to hurt".

Format: `- [area] what's suboptimal → better approach (why it matters). Noted YYYY-MM-DD.` Remove an entry when it's done or rejected; rejected entries become a line in `docs/status.md` Decisions.

## Open

- [core] `Error` codes such as `InvalidArgumentIGuess` and `CouldBeAProblem` are vague, and `operator bool` logs as a side effect → give each code one clear meaning, and keep logging out of the bool conversion (users of the lib need to know exactly what failed, and a check shouldn't print). Noted 2026-11-17.
- [build] `premake5 build` falls back to a hard-coded `C:\mingw64\bin` when `g++` isn't on `PATH` (carried over from `build.ps1`) → detect the toolchain or document it as a requirement (other machines and CI won't have that path). Noted 2026-11-17.
- [build] Both project premake files repeat the same warning flags (`-Wunused-result` twice) and config blocks → move shared compiler/config settings into one `premake/common.lua` (one place to change flags, and fewer filter mistakes). Noted 2026-11-17.
- [renderer] The `Renderer` constructor calls `std::exit(1)` when device or swapchain creation fails, and the swapchain message logs the device's error code → return the `Error` through `Renderer::Create` and let the app decide (a library must not end the user's process; and the message should carry the swapchain's own error). Noted 2026-11-20.
- [platform] The app reads `window.hasResized`/`window.dimensions` directly and resets the flag itself → a `ConsumeResize()`-style accessor that returns the new size and clears the flag (one call, can't forget the reset, fields can become private). Noted 2026-11-20.
- [rhi_dx12] `Fence::Flush()` now returns its `Error`, but every caller ignores it (`Device::WaitIdle`, `~Fence`, `~Swapchain`, `Swapchain::Resize`) → return it from `WaitIdle`/`Resize` and log it in destructors (a timed-out or device-removed flush goes unnoticed, and resize continues as if the GPU were idle). Noted 2026-12-07.
- [rhi_dx12] `Fence` move-assignment overwrites `fence` and `fenceEvent` without flushing the old fence or closing the old event → flush and close first, or delete the move since nothing uses it (leaked event handle, GPU work not waited for). Noted 2026-12-07.
- [rhi_dx12] HRESULTs are printed ad hoc (decimal, `reinterpret_cast<void*>(hr)`, the magic number `-2005270523` for `DXGI_ERROR_DEVICE_REMOVED`) → one helper that formats an HRESULT as hex and appends `GetDeviceRemovedReason()` when the device is gone (readable, searchable errors, one place to get it right). Noted 2026-12-08.
- [core] `Error` declares an empty `~Error() {}`, which suppresses its implicit move constructor and move assignment → remove it (every `return err;` and `std::move(err)` copies the message string instead of moving it). Noted 2026-12-08.
- [rhi_dx12] The SRV heap uses `ExampleDescriptorHeapAllocator`, copied from the ImGui sample → replace it with an engine descriptor allocator when the binding model is designed in M5 (graphics pipeline) (the sample is fixed-size and ImGui-specific). Noted 2026-11-17.
