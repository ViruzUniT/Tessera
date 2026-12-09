#include <tessera/rhi_dx12/device.h>

namespace Tessera {
Error Device::Create(Ref<Device>& device) {
  Error err;
  Ref<Device> tempDevice(new Device(err));
  if (err)
    return err;

  device = tempDevice;
  return Error{};
}
Result<Swapchain*> Device::CreateSwapchain(bool fullscreen, Vec2Rounded dimensions, HWND hwnd) {
  Scope<Swapchain> swapchain;
  Error err = Swapchain::Create(swapchain, fullscreen, dimensions, hwnd, fence.get(), getDevice(),
    getFactory(), getCmdQueue());
  if (err)
    return err;
  swapchains.push_back(std::move(swapchain));
  return swapchains.back().get();
}

Device::Device(Error& err) {
  logTrace("Creating Device");
  HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_1, IID_PPV_ARGS(&device));
  if (FAILED(hr)) {
    err = Error{PlatformError, "Device Could not be created"};
    return;
  }

  logTrace("Creating cmdQueue");
  err = createCmdQueue();
  if (err) {
    return;
  }

  logTrace("Creating Fence");
  err = createFence();
  if (err) {
    return;
  }

  logTrace("Creating Cmd Alloc");
  err = createCommandAllocator();
  if (err) {
    return;
  }

  logTrace("Creating Cmd List");
  err = createCommandList();
  if (err)
    return;

  logTrace("Creating Factory");
  hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory));
  if (FAILED(hr)) {
    err = Error{Unknown, std::format("Creating the factory failed: {}", hr)};
    return;
  }

  logTrace("Creating srv heap");
  err = createSrvHeap();
}

Result<DefaultBufferHandle> Device::CreateVertexBuffer(std::span<const Vertex> data) {
  if (data.size_bytes() > std::numeric_limits<uint32_t>::max())
    return Error{InvalidArgument, "The data is to big for a uint32"};

  Result defaultBuffer = createVertexBuffer(data.size_bytes(), sizeof(Vertex));
  if (!defaultBuffer.has_value())
    return defaultBuffer.error();
  Result uploadBuffer = createUploadBuffer(data.size_bytes());
  if (!uploadBuffer.has_value())
    return uploadBuffer.error();

  // Map the Upload Buf
  void* uploadBufferAddr;
  D3D12_RANGE readRange{0, 0};
  HRESULT hr = uploadBuffer.value()->Map(0, &readRange, &uploadBufferAddr);
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("Mapping the upload buffer failed: {}", hr)};

  D3D12_RANGE writtenRange{0, data.size_bytes()};
  memcpy(uploadBufferAddr, data.data(), data.size_bytes());
  uploadBuffer.value()->Unmap(0, &writtenRange);

  // Reset Upload List and Upload Alloc
  hr = uploadAlloc->Reset();
  if (FAILED(hr))
    return Error{
      Unknown, std::format("Resetting the command allocator for the vertex upload failed: {}", hr)
    };
  hr = uploadList->Reset(uploadAlloc, nullptr);
  if (FAILED(hr))
    return Error{
      Unknown, std::format("Resetting the command list for the vertex upload failed: {}", hr)
    };

  // Record the copy
  uploadList->CopyBufferRegion(defaultBuffer.value().vertexBuffer.get(), 0, uploadBuffer.value(),
    0, data.size_bytes());

  // Set the resource barrier (or smth like that)
  D3D12_RESOURCE_BARRIER vertexBufferBarrier{
    .Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION,
    .Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE,
    .Transition{
      .pResource = defaultBuffer.value().vertexBuffer.get(),
      .Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
      .StateBefore = D3D12_RESOURCE_STATE_COPY_DEST,
      .StateAfter = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER,
    },
  };
  uploadList->ResourceBarrier(1, &vertexBufferBarrier);

  // Close the List
  hr = uploadList->Close();
  if (FAILED(hr)) {
    return Error{Unknown, std::format("Closing the vertex upload command list failed: {}", hr)};
  }

  // Exec
  Error err = ExecuteCommandList(uploadList);
  if (err)
    return err;

  Result res = fence->SignalAndWait();
  if (!res)
    return res.error();

  defaultBuffers.push_back(std::move(defaultBuffer.value()));
  return static_cast<DefaultBufferHandle>(defaultBuffers.size() - 1);
}

Error Device::CreatePipeline() {
  D3D12_INPUT_ELEMENT_DESC vertexLayout[] = {
    {"Position", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
      0},
  };

  Shader rootSignatureShader("rootSignature");
  Shader vertexShader("vertex");
  Shader pixelShader("pixel");

  HRESULT hr = device->CreateRootSignature(0, rootSignatureShader.GetBuffer(),
    rootSignatureShader.GetSize(), IID_PPV_ARGS(&rootSignature));
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("Creating root signature failed: {}", hr)};

  D3D12_GRAPHICS_PIPELINE_STATE_DESC gfxPsod{};
  gfxPsod.pRootSignature = rootSignature;
  gfxPsod.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
  gfxPsod.InputLayout.NumElements = _countof(vertexLayout);
  gfxPsod.InputLayout.pInputElementDescs = vertexLayout;
  gfxPsod.VS.pShaderBytecode = vertexShader.GetBuffer();
  gfxPsod.VS.BytecodeLength = vertexShader.GetSize();
  gfxPsod.PS.pShaderBytecode = pixelShader.GetBuffer();
  gfxPsod.PS.BytecodeLength = pixelShader.GetSize();
  gfxPsod.RasterizerState = {
    .FillMode = D3D12_FILL_MODE_SOLID,
    .CullMode = D3D12_CULL_MODE_NONE,
    .FrontCounterClockwise = false,
    .DepthBias = 0,
    .DepthBiasClamp = 0,
    .SlopeScaledDepthBias = 0,
    .DepthClipEnable = false,
    .MultisampleEnable = false,
    .AntialiasedLineEnable = false,
    .ForcedSampleCount = 0,
    .ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF,
  };
  gfxPsod.StreamOutput = {
    .pSODeclaration = nullptr,
    .NumEntries = 0,
    .pBufferStrides = nullptr,
    .NumStrides = 0,
    .RasterizedStream = 0,
  };
  gfxPsod.NumRenderTargets = 1;
  gfxPsod.RTVFormats[0] = Swapchain::COLOR_FORMAT;
  gfxPsod.DSVFormat = DXGI_FORMAT_UNKNOWN;
  gfxPsod.BlendState.AlphaToCoverageEnable = false;
  gfxPsod.BlendState.IndependentBlendEnable = false;
  gfxPsod.BlendState.RenderTarget[0] = {
    .BlendEnable = false,
    .LogicOpEnable = false,
    .SrcBlend = D3D12_BLEND_ZERO,
    .DestBlend = D3D12_BLEND_ZERO,
    .BlendOp = D3D12_BLEND_OP_ADD,
    .SrcBlendAlpha = D3D12_BLEND_ZERO,
    .DestBlendAlpha = D3D12_BLEND_ZERO,
    .BlendOpAlpha = D3D12_BLEND_OP_ADD,
    .LogicOp = D3D12_LOGIC_OP_NOOP,
    .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL,
  };
  gfxPsod.DepthStencilState = {
    .DepthEnable = false,
    .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO,
    .DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS,
    .StencilEnable = false,
    .StencilReadMask = 0,
    .StencilWriteMask = 0,
    .FrontFace =
      {
        .StencilFailOp = D3D12_STENCIL_OP_ZERO,
        .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
        .StencilPassOp = D3D12_STENCIL_OP_KEEP,
        .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS,
      },
    .BackFace = {
      .StencilFailOp = D3D12_STENCIL_OP_ZERO,
      .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
      .StencilPassOp = D3D12_STENCIL_OP_KEEP,
      .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS,
    },
  };
  gfxPsod.SampleMask = 0xFFFFFFFF;
  gfxPsod.SampleDesc.Count = 1;
  gfxPsod.SampleDesc.Quality = 0;
  gfxPsod.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  gfxPsod.DS.BytecodeLength = 0;
  gfxPsod.DS.pShaderBytecode = nullptr;
  gfxPsod.HS.BytecodeLength = 0;
  gfxPsod.HS.pShaderBytecode = nullptr;
  gfxPsod.GS.BytecodeLength = 0;
  gfxPsod.GS.pShaderBytecode = nullptr;
  gfxPsod.NodeMask = 0;
  gfxPsod.CachedPSO.CachedBlobSizeInBytes = 0;
  gfxPsod.CachedPSO.pCachedBlob = nullptr;
  gfxPsod.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;

  hr = device->CreateGraphicsPipelineState(&gfxPsod, IID_PPV_ARGS(&pipelineState));
  if (FAILED(hr))
    return Error{
      InvalidArgument, std::format("Creating the graphics pipelineState failed: {}", hr)
    };
  return Error{};
}

Error Device::ExecuteCommandList(ID3D12CommandList* cmdList) {
  ID3D12CommandList* list[] = {cmdList};
  cmdQueue->ExecuteCommandLists(1, list);
  return Error{};
}

Error Device::BeginFrame(Swapchain* swapchain) {
  if (swapchain == nullptr)
    return Error{InvalidArgument, "Could not begin frame: swapchain is nullptr"};
  ID3D12CommandAllocator* cmdAlloc = cmdAllocs[frameIndex].get();

  swapchain->setCurrentBuffer();

  Error err = fence->Wait(fenceValues[frameIndex]);
  if (err)
    return err;
  HRESULT hr = cmdAlloc->Reset();
  if (FAILED(hr))
    return Error{Unknown, std::format("Command allocator reset failed: {}", hr)};

  hr = cmdList->Reset(cmdAlloc, pipelineState.get());
  if (FAILED(hr)) {
    if (hr == -2005270523) {
      HRESULT reason = device->GetDeviceRemovedReason();
      logDebug(std::format("Device removed reason: {:#010X}", static_cast<uint32_t>(reason)));
    }

    return Error{
      Unknown, std::format("Command list reset failed: {}", reinterpret_cast<void*>(hr))
    };
  }

  D3D12_RESOURCE_BARRIER barr = {};
  barr.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barr.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  barr.Transition.pResource = swapchain->getCurrentBuffer();
  barr.Transition.Subresource = 0;
  barr.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
  barr.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;

  cmdList->ResourceBarrier(1, &barr);
  auto currentRtvHandle = swapchain->getCurrentRtvHandle();
  cmdList->ClearRenderTargetView(currentRtvHandle, (f32[4]){.4f, .4f, .8f, 1.f}, 0, nullptr);
  cmdList->OMSetRenderTargets(1, swapchain->getCurrentRtvHandlePtr(), false, nullptr);

  return Error{};
}

Error Device::SignalFrame() {
  auto res = fence->Signal();
  if (res.has_value()) {
    fenceValues[frameIndex] = res.value();
    moveFrameIndex();
    return Error{};
  }
  return res.error();
}

Error Device::EndFrame(Swapchain* swapchain) {
  D3D12_RESOURCE_BARRIER barr = {};
  barr.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barr.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  barr.Transition.pResource = swapchain->getCurrentBuffer();
  barr.Transition.Subresource = 0;
  barr.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
  barr.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;

  cmdList->ResourceBarrier(1, &barr);

  HRESULT hr = cmdList->Close();
  if (FAILED(hr))
    return Error{Unknown, std::format("Command list close failed: {}", hr)};

  return Error{};
}

Error Device::Submit() {
  Error err;
  err = ExecuteCommandList(cmdList);
  return err;
}

void Device::ConfigureRasterizer(const Vec2Rounded windowDimensions) {
  D3D12_VIEWPORT vp;
  vp.TopLeftX = vp.TopLeftY = 0;
  vp.Width = windowDimensions.x;
  vp.Height = windowDimensions.y;
  vp.MinDepth = 0.f;
  vp.MaxDepth = 1.f;
  cmdList->RSSetViewports(1, &vp);

  RECT scRect;
  scRect.left = scRect.top = 0;
  scRect.right = windowDimensions.x;
  scRect.bottom = windowDimensions.y;
  cmdList->RSSetScissorRects(1, &scRect);
}

void Device::Draw(const Vec2Rounded windowDimensions) {
  SetPipelineState();
  ConfigureInputAssembler();
  ConfigureRasterizer(windowDimensions);
  ConfigureOutputMerger();
  cmdList->DrawInstanced(_countof(verticies), 1, 0, 0);
}

Error Device::createCmdQueue() {
  D3D12_COMMAND_QUEUE_DESC cmdQueDesc = {};
  cmdQueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  cmdQueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
  cmdQueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
  cmdQueDesc.NodeMask = 0;
  HRESULT hr = device->CreateCommandQueue(&cmdQueDesc, IID_PPV_ARGS(&cmdQueue));
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("cmdQueue could not be created: {}", hr)};
  return Error{};
}
Error Device::createFence() {
  Error err;
  fence = std::make_unique<Fence>(device.get(), cmdQueue, err);
  if (err)
    return err;
  err = fence->validate();
  if (err)
    return err;
  return Error{};
}

Error Device::createCommandAllocator() {
  auto createCmdAlloc = [](ID3D12Device10* device, ComScope<ID3D12CommandAllocator>& cmdAlloc) {
    HRESULT hr =
      device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&cmdAlloc));
    if (FAILED(hr)) {
      return Error{
        InvalidArgument, std::format("Command Allocator could not be created: {}", hr)
      };
    }
    return Error{};
  };

  for (size_t i = 0; i < cmdAllocs.size(); i++) {
    if (Error err = createCmdAlloc(device.get(), cmdAllocs[i]); err)
      return err;
  }
  Error err = createCmdAlloc(device.get(), uploadAlloc);

  return err;
}

Error Device::createCommandList() {
  auto createCmdList = [](ID3D12Device10* device, ID3D12CommandAllocator* cmdAlloc,
                         ComScope<ID3D12GraphicsCommandList7>& cmdList) {
    HRESULT hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, cmdAlloc, nullptr,
      IID_PPV_ARGS(&cmdList));
    if (FAILED(hr))
      return Error{InvalidArgument, std::format("Command list could not be created: {}", hr)};
    hr = cmdList->Close();
    if (FAILED(hr))
      return Error{Unknown, std::format("Command list couldn't be closed: {}", hr)};
    return Error{};
  };

  Error err = createCmdList(device.get(), cmdAllocs[0], cmdList);
  if (err)
    return err;

  err = createCmdList(device.get(), uploadAlloc, uploadList);
  return err;
}

Result<ComScope<ID3D12Resource2>> Device::createUploadBuffer(size_t bufSize) {
  ComScope<ID3D12Resource2> uploadBuffer;
  D3D12_HEAP_PROPERTIES hpUpload{
    .Type = D3D12_HEAP_TYPE_UPLOAD,
    .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
    .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
    .CreationNodeMask = 0,
    .VisibleNodeMask = 0
  };
  D3D12_RESOURCE_DESC rd{
    .Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
    .Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
    .Width = bufSize,
    .Height = 1,
    .DepthOrArraySize = 1,
    .MipLevels = 1,
    .Format = DXGI_FORMAT_UNKNOWN,
    .SampleDesc = {.Count = 1, .Quality = 0},
    .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
    .Flags = D3D12_RESOURCE_FLAG_NONE
  };
  HRESULT hr = device->CreateCommittedResource(&hpUpload, D3D12_HEAP_FLAG_NONE, &rd,
    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("Creating an upload resource failed: {}", hr)};
  return std::move(uploadBuffer);
}

Result<DefaultBuffer> Device::createVertexBuffer(uint32_t bufSize, uint32_t singleItemSize) {
  if (singleItemSize == 0 || bufSize == 0 || bufSize < singleItemSize) {
    return Error{
      InvalidArgument,
      std::format("Vertex buffer could not be created. Check that bufSize and singleItemSize are "
                  "not 0 and that bufSize is bigger or equal singleItemSize: "
                  "bufSize ({}), singleItemSize({})",
        bufSize, singleItemSize)
    };
  }
  // Buf config
  D3D12_HEAP_PROPERTIES hpDefault{
    .Type = D3D12_HEAP_TYPE_DEFAULT,
    .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
    .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
    .CreationNodeMask = 0,
    .VisibleNodeMask = 0
  };

  D3D12_RESOURCE_DESC rd{
    .Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
    .Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
    .Width = bufSize,
    .Height = 1,
    .DepthOrArraySize = 1,
    .MipLevels = 1,
    .Format = DXGI_FORMAT_UNKNOWN,
    .SampleDesc = {.Count = 1, .Quality = 0},
    .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
    .Flags = D3D12_RESOURCE_FLAG_NONE
  };

  auto buf = DefaultBuffer{};

  // Create Bufs
  HRESULT hr = device->CreateCommittedResource(&hpDefault, D3D12_HEAP_FLAG_NONE, &rd,
    D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buf.vertexBuffer));
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("Creating a default resource failed: {}", hr)};

  buf.vbv.BufferLocation = buf.vertexBuffer->GetGPUVirtualAddress();
  buf.vbv.SizeInBytes = bufSize;
  buf.vbv.StrideInBytes = singleItemSize;
  buf.vertexCount = bufSize / singleItemSize;

  return std::move(buf);
}

Error Device::createSrvHeap() {
  D3D12_DESCRIPTOR_HEAP_DESC desc{};
  desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
  desc.NumDescriptors = 64;
  desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
  desc.NodeMask = 0;

  HRESULT hr = device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&srvDescriptorHeap));
  if (FAILED(hr))
    return Error{InvalidArgument, std::format("Creating the SRV heap failed: {}", hr)};

  srvHeap = std::make_unique<ExampleDescriptorHeapAllocator>();
  srvHeap->Create(device.get(), srvDescriptorHeap.get());
  return Error{};
}
};  // namespace Tessera
