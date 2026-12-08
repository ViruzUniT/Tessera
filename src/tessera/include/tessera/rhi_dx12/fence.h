#pragma once

#include <tessera/pch.h>

namespace Tessera {
struct Fence : NonCopyable {
  Fence() = delete;
  Fence(ID3D12Device10* device, ID3D12CommandQueue* cmdQueue, Error& err,
    uint32_t timeBeforeTimeoutMS = 20000);

  Fence& operator=(Fence&& other);
  ~Fence();

  [[nodiscard]] inline Error Flush() {
    auto res = SignalAndWait();
    return res ? Error{} : std::move(res).error();
  }

  inline ID3D12Fence1* getFence() const noexcept { return fence.get(); }

  [[nodiscard]] Result<uint64_t> Signal();
  [[nodiscard]] Error Wait(uint64_t value);
  [[nodiscard]] Result<uint64_t> SignalAndWait();

  inline uint64_t GetCompletedValue() { return fence->GetCompletedValue(); }

  [[nodiscard]] Error validate() const noexcept;

 private:
  uint64_t fenceValue = 0;
  DWORD timeBeforeTimeoutMS;
  HANDLE fenceEvent = nullptr;
  ComScope<ID3D12Fence1> fence;

  ID3D12CommandQueue* cmdQueue;
};
}  // namespace Tessera
