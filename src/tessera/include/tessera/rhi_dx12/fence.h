#pragma once

#include <tessera/pch.h>

namespace Tessera {
struct Fence : NonCopyable {
  Fence() = delete;
  Fence(ID3D12Device10* device, ID3D12CommandQueue* cmdQueue, Error& err,
    uint32_t timeBeforeTimeoutMS = 20000);

  ~Fence();

  inline Error Flush() {
    auto res = SignalAndWait();
    return res ? Error{} : std::move(res).error();
  }

  inline ID3D12Fence1* getFence() const noexcept { return fence.get(); }

  Result<uint64_t> Signal();
  Error Wait(uint64_t value);
  Result<uint64_t> SignalAndWait();

  inline uint64_t GetCompletedValue() { return fence->GetCompletedValue(); }

  Error validate() const noexcept;
  Fence& operator=(Fence&& other);

 private:
  uint64_t fenceValue = 0;
  DWORD timeBeforeTimeoutMS;
  HANDLE fenceEvent = nullptr;
  ComScope<ID3D12Fence1> fence;

  ID3D12CommandQueue* cmdQueue;
};
}  // namespace Tessera
