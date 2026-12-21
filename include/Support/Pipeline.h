//===- Pipeline.h - GPU Pipeline Description --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//
//
//===----------------------------------------------------------------------===//

#ifndef OFFLOADTEST_SUPPORT_PIPELINE_H
#define OFFLOADTEST_SUPPORT_PIPELINE_H

#include "API/AccelerationStructure.h"
#include "API/Enums.h"
#include "API/Resources.h"
#include "API/Sampler.h"
#include "API/Viewport.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/YAMLTraits.h"
#include <array>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace offloadtest {

enum class Stages {
  // Compute
  Compute,

  // Traditional Raster
  Vertex,
  Hull,
  Domain,
  Geometry,
  Pixel,

  // Mesh Shader Raster
  Amplification,
  Mesh,

  // Ray Tracing
  RayGeneration,
  Miss,
  ClosestHit,
  AnyHit,
  Intersection,
  Callable
};
inline constexpr std::array AllStages = {
    Stages::Compute,       Stages::Vertex,     Stages::Hull,
    Stages::Domain,        Stages::Geometry,   Stages::Pixel,
    Stages::Amplification, Stages::Mesh,       Stages::RayGeneration,
    Stages::Miss,          Stages::ClosestHit, Stages::AnyHit,
    Stages::Intersection,  Stages::Callable,
};
inline constexpr size_t NumStages = AllStages.size();

inline constexpr bool isRayTracingStage(Stages S) {
  switch (S) {
  case Stages::RayGeneration:
  case Stages::Miss:
  case Stages::ClosestHit:
  case Stages::AnyHit:
  case Stages::Intersection:
  case Stages::Callable:
    return true;
  case Stages::Compute:
  case Stages::Vertex:
  case Stages::Hull:
  case Stages::Domain:
  case Stages::Geometry:
  case Stages::Pixel:
  case Stages::Amplification:
  case Stages::Mesh:
    return false;
  }
  llvm_unreachable("All stages handled");
}

enum class ShaderPipelineKind {
  Compute,
  TraditionalRaster,
  MeshShaderRaster,
  RayTracing
};

enum class Rule { BufferExact, BufferFloatULP, BufferFloatEpsilon };

enum class DenormMode { Any, FTZ, Preserve };

enum class DataFormat {
  Hex8,
  Hex16,
  Hex32,
  Hex64,
  UInt16,
  UInt32,
  UInt64,
  Int16,
  Int32,
  Int64,
  Float16,
  Float32,
  Float64,
  Depth32,
  Bool,
};

enum class DescriptorKind { UAV, SRV, CBV, SAMPLER };

static inline DescriptorKind getDescriptorKind(ResourceKind RK) {
  switch (RK) {
  case ResourceKind::Buffer:
  case ResourceKind::StructuredBuffer:
  case ResourceKind::ByteAddressBuffer:
  case ResourceKind::Texture1D:
  case ResourceKind::Texture1DArray:
  case ResourceKind::Texture2D:
  case ResourceKind::Texture2DArray:
  case ResourceKind::Texture3D:
  case ResourceKind::TextureCube:
  case ResourceKind::TextureCubeArray:
  case ResourceKind::AccelerationStructure:
    return DescriptorKind::SRV;

  case ResourceKind::RWStructuredBuffer:
  case ResourceKind::RWBuffer:
  case ResourceKind::RWByteAddressBuffer:
  case ResourceKind::RWTexture1D:
  case ResourceKind::RWTexture1DArray:
  case ResourceKind::RWTexture2D:
  case ResourceKind::RWTexture2DArray:
  case ResourceKind::RWTexture3D:
    return DescriptorKind::UAV;

  case ResourceKind::ConstantBuffer:
    return DescriptorKind::CBV;

  case ResourceKind::Sampler:
    return DescriptorKind::SAMPLER;
  case ResourceKind::SampledTexture2D:
    llvm_unreachable("Sampled textures aren't supported!");
  }
  llvm_unreachable("All cases handled");
}

struct YAMLSampler {
  std::string Name;
  FilterMode MinFilter = FilterMode::Linear;
  FilterMode MagFilter = FilterMode::Linear;
  AddressMode Address = AddressMode::Clamp;
  float MinLOD = 0.0f;
  float MaxLOD = std::numeric_limits<float>::max();
  float MipLODBias = 0.0f;
  CompareFunction ComparisonOp = CompareFunction::Never;
  SamplerKind Kind = SamplerKind::Sampler;
};

struct DirectXBinding {
  uint32_t Register;
  uint32_t Space;
};

struct VulkanBinding {
  uint32_t Binding;
  std::optional<uint32_t> CounterBinding;
};

struct OutputProperties {
  int Height;
  int Width;
  int Depth;
  int MipLevels = 1;
  int ArraySlices = 1;
};

static inline uint32_t getFormatSize(DataFormat Format) {
  switch (Format) {
  case DataFormat::Hex8:
    return 1;
  case DataFormat::Hex16:
  case DataFormat::UInt16:
  case DataFormat::Int16:
  case DataFormat::Float16:
    return 2;
  case DataFormat::Hex32:
  case DataFormat::UInt32:
  case DataFormat::Int32:
  case DataFormat::Float32:
  case DataFormat::Depth32:
  case DataFormat::Bool:
    return 4;
  case DataFormat::Hex64:
  case DataFormat::UInt64:
  case DataFormat::Int64:
  case DataFormat::Float64:
    return 8;
  }
  llvm_unreachable("All cases covered.");
}

struct CPUBuffer {
  std::string Name;
  DataFormat Format;
  int Channels;
  int Stride;
  uint32_t ArraySize;
  // Data can contain one block of data for a singular resource
  // or multiple blocks for a resource array.
  llvm::SmallVector<std::unique_ptr<char[]>> Data;
  size_t Size;
  OutputProperties OutputProps;
  // Counters can contain one counter value for a singular resource
  // or multiple values for an array of resources with counters.
  llvm::SmallVector<uint32_t> Counters;

  uint32_t size() const { return Size; }

  uint32_t getSingleElementSize() const { return getFormatSize(Format); }

  uint32_t getElementSize() const {
    if (Stride > 0)
      return Stride;
    return getSingleElementSize() * Channels;
  }

  // The natural per-row byte size of this buffer when interpreted as a 2D
  // image (no padding).
  uint32_t getImageRowBytes() const {
    return OutputProps.Width * getElementSize();
  }

  // Copy a 2D image readback from a GPU mapping into Data[0]. The host
  // buffer is tightly packed with top-left origin. SrcRowPitch is the
  // source's per-row stride in bytes; pass `getImageRowBytes()` when the
  // source is tightly packed (Vulkan / Metal), or the GPU's reported pitch
  // when the source has row padding (e.g., D3D12's 256-byte aligned rows).
  void copyFromTexture(const void *Src, size_t SrcRowPitch);
};

struct Result {
  std::string Name;
  Rule ComparisonRule;
  std::string Actual;
  std::string Expected;
  CPUBuffer *ActualPtr = nullptr;
  CPUBuffer *ExpectedPtr = nullptr;
  DenormMode DM = DenormMode::Any;
  unsigned ULPT; // ULP Tolerance
  double Epsilon;
  double ZeroTolerance = 0.0; // Absolute tolerance for near-zero comparisons
};

struct TLASDesc;

struct Resource {
  ResourceKind Kind;
  std::string Name;
  std::optional<DirectXBinding> DXBinding;
  std::optional<VulkanBinding> VKBinding;
  std::optional<uint32_t> HeapIndex;
  CPUBuffer *BufferPtr = nullptr;
  YAMLSampler *SamplerPtr = nullptr;
  bool HasCounter = false;
  std::optional<uint32_t> TilesMapped;
  bool IsReserved = false;
  TLASDesc *TLASPtr = nullptr;

  bool isAccelerationStructure() const {
    return Kind == ResourceKind::AccelerationStructure;
  }

  bool isRaw() const {
    switch (Kind) {
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
    case ResourceKind::Sampler:
    case ResourceKind::SampledTexture2D:
    case ResourceKind::AccelerationStructure:
      return false;
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
      return true;
    }
    llvm_unreachable("All cases handled");
  }

  bool isSampler() const {
    switch (Kind) {
    case ResourceKind::Sampler:
      return true;
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
    case ResourceKind::SampledTexture2D:
    case ResourceKind::AccelerationStructure:
      return false;
    }
    llvm_unreachable("All cases handled");
  }

  bool isBuffer() const {
    switch (Kind) {
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
      return true;
    case ResourceKind::Sampler:
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
    case ResourceKind::SampledTexture2D:
    case ResourceKind::AccelerationStructure:
      return false;
    }
    llvm_unreachable("All cases handled");
  }

  bool isTexture() const {
    switch (Kind) {
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
    case ResourceKind::SampledTexture2D:
      return true;
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
    case ResourceKind::Sampler:
    case ResourceKind::AccelerationStructure:
      return false;
    }
    llvm_unreachable("All cases handled");
  }

  bool isTextureArray() const {
    switch (Kind) {
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::TextureCubeArray:
      return true;
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::Sampler:
    case ResourceKind::SampledTexture2D:
    case ResourceKind::AccelerationStructure:
      return false;
    }
    llvm_unreachable("All cases handled");
  }

  bool isTextureCube() const {
    switch (Kind) {
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
      return true;
    default:
      return false;
    }
  }

  ResourceDimension getTextureDimension() const {
    assert(isTexture() && "Only textures have a dimension");
    switch (Kind) {
    case ResourceKind::Texture1D:
    case ResourceKind::RWTexture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::RWTexture1DArray:
      return ResourceDimension::Dim1D;
    case ResourceKind::Texture2D:
    case ResourceKind::RWTexture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::SampledTexture2D:
      return ResourceDimension::Dim2D;
    case ResourceKind::Texture3D:
    case ResourceKind::RWTexture3D:
      return ResourceDimension::Dim3D;
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
      return ResourceDimension::Cube;
    case ResourceKind::Buffer:
    case ResourceKind::RWBuffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::ConstantBuffer:
    case ResourceKind::Sampler:
    case ResourceKind::AccelerationStructure:
      llvm_unreachable("Not a texture kind");
    }
    llvm_unreachable("All cases handled");
  }

  // The number of image layers backing this texture. Validation constrains
  // this per kind: 1 for non-array textures, 6 for a cube, and a multiple of
  // 6 for a cube array.
  uint32_t getTextureArraySlices() const {
    assert(isTexture() && "Only textures have array slices");
    return static_cast<uint32_t>(BufferPtr->OutputProps.ArraySlices);
  }

  bool isByteAddressBuffer() const {
    switch (Kind) {
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::RWByteAddressBuffer:
      return true;
    default:
      return false;
    }
  }

  bool isStructuredBuffer() const {
    switch (Kind) {
    case ResourceKind::StructuredBuffer:
    case ResourceKind::RWStructuredBuffer:
      return true;
    default:
      return false;
    }
  }

  bool isSampledTexture() const {
    switch (Kind) {
    case ResourceKind::SampledTexture2D:
      return true;
    default:
      return false;
    }
  }

  uint32_t getElementSize() const {
    assert(!isSampler() && !isAccelerationStructure() &&
           "Samplers and AS do not have element size");
    // ByteAddressBuffers are treated as 4-byte elements to match their memory
    // format.
    return isByteAddressBuffer() ? 4 : BufferPtr->getElementSize();
  }

  uint32_t getArraySize() const;

  uint32_t size() const {
    assert(!isSampler() && !isAccelerationStructure() &&
           "Samplers and AS do not have size");
    return BufferPtr->size();
  }

  bool isReadWrite() const {
    switch (Kind) {
    case ResourceKind::Buffer:
    case ResourceKind::StructuredBuffer:
    case ResourceKind::ByteAddressBuffer:
    case ResourceKind::Texture1D:
    case ResourceKind::Texture1DArray:
    case ResourceKind::Texture2D:
    case ResourceKind::Texture2DArray:
    case ResourceKind::Texture3D:
    case ResourceKind::TextureCube:
    case ResourceKind::TextureCubeArray:
    case ResourceKind::ConstantBuffer:
    case ResourceKind::Sampler:
    case ResourceKind::SampledTexture2D:
    case ResourceKind::AccelerationStructure:
      return false;
    case ResourceKind::RWBuffer:
    case ResourceKind::RWStructuredBuffer:
    case ResourceKind::RWByteAddressBuffer:
    case ResourceKind::RWTexture1D:
    case ResourceKind::RWTexture1DArray:
    case ResourceKind::RWTexture2D:
    case ResourceKind::RWTexture2DArray:
    case ResourceKind::RWTexture3D:
      return true;
    }
    llvm_unreachable("All cases handled");
  }

  bool isReadOnly() const { return !isReadWrite(); }
};

struct DescriptorSet {
  llvm::SmallVector<Resource> Resources;
};
namespace dx {
enum class RootParamKind {
  Constant,
  DescriptorTable,
  RootDescriptor,
};

struct RootResource : public Resource {};

struct RootConstant {
  CPUBuffer *BufferPtr;
  std::string Name;
};

struct RootParameter {
  RootParamKind Kind;

  std::variant<RootConstant, RootResource> Data;
};
struct Settings {
  llvm::SmallVector<RootParameter> RootParams;
};
} // namespace dx

struct RuntimeSettings {
  dx::Settings DX;
};

struct VertexAttribute {
  DataFormat Format;
  int Channels;
  int Offset;
  std::string Name;

  uint32_t size() const { return getFormatSize(Format) * Channels; }
};

struct StencilState {
  bool Enabled = false;
  uint32_t ClearValue = 0;
  CompareFunction ComparisonOp = CompareFunction::Equal;
};

struct IOBindings {
  std::string VertexBuffer;
  CPUBuffer *VertexBufferPtr = nullptr;
  llvm::SmallVector<VertexAttribute> VertexAttributes;

  std::string RenderTarget;
  CPUBuffer *RTargetBufferPtr = nullptr;
  PrimitiveTopology Topology = PrimitiveTopology::TriangleList;

  uint32_t SampleCount = 1;

  // Set if Topology == PatchList. Validated in
  // Pipeline.cpp::validatePipelineKind. Valid range is 1..32 (matches both
  // D3D12's per-CP-patchlist topologies and Vulkan's
  // VkPipelineTessellationStateCreateInfo::patchControlPoints).
  std::optional<uint32_t> PatchControlPoints;

  // Leave both empty to use one full-target viewport and scissor.
  llvm::SmallVector<Viewport> Viewports;
  llvm::SmallVector<ScissorRect> Scissors;

  uint32_t getViewportCount() const {
    return Viewports.empty() ? 1 : static_cast<uint32_t>(Viewports.size());
  }

  llvm::SmallVector<Viewport> getViewports() const;
  llvm::SmallVector<ScissorRect> getScissors() const;

  uint32_t getVertexStride() const {
    uint32_t Stride = 0;
    for (auto VA : VertexAttributes)
      Stride += VA.size();
    return Stride;
  }
};

// Describes a contiguous group of bytes in a push constant block.
struct PushConstantValue {
  // Format used to describe those bytes in the YAML.
  DataFormat Format;
  // The bytes of this group.
  llvm::SmallVector<char, 4> Data;
  // The offset of this group from the start of the push constant buffer.
  uint32_t OffsetInBytes;
};

// Describes the content of the push constant buffer.
struct PushConstantBlock {
  // The stages this is push constant is active for.
  Stages Stage;

  // The values/group of values composing this buffer.
  llvm::SmallVector<PushConstantValue> Values;

  // True if there are no push constants.
  bool empty() const { return size() == 0; }

  // Layout the push constant content in output.
  void getContent(llvm::SmallVectorImpl<uint8_t> &Output) const;

  // Returns the size in bytes of the whole push constant once laid out.
  uint32_t size() const;
};

struct SpecializationConstant {
  uint32_t ConstantID;
  DataFormat Type;
  std::string Value;
};

struct Shader {
  Stages Stage;
  std::string Entry;
  std::unique_ptr<llvm::MemoryBuffer> Shader;
  llvm::SmallVector<SpecializationConstant> SpecializationConstants;
};

struct DispatchParametersSet {
  std::array<uint32_t, 3> DispatchGroupCount = {1, 1, 1};
  std::optional<uint32_t> VertexCount;
  uint32_t InstanceCount = 1;
  uint32_t FirstVertex = 0;
  uint32_t FirstInstance = 0;
};

struct TriangleGeometry {
  std::string VertexBuffer;
  CPUBuffer *VertexBufferPtr = nullptr;
  Format VertexFormat = Format::RGB32Float;
  uint32_t VertexStride = 12;
  uint32_t VertexCount = 0;
  std::string IndexBuffer;
  CPUBuffer *IndexBufferPtr = nullptr;
  IndexFormat IdxFormat = IndexFormat::Uint32;
  uint32_t IndexCount = 0;
  bool Opaque = true;
  std::optional<std::array<float, 12>> Transform;
};

struct AABBGeometry {
  std::string AABBBuffer;
  CPUBuffer *AABBBufferPtr = nullptr;
  uint32_t AABBCount = 0;
  uint32_t AABBStride = 24;
  bool Opaque = true;
};

struct BLASDesc {
  std::string Name;
  llvm::SmallVector<TriangleGeometry> Triangles;
  llvm::SmallVector<AABBGeometry> AABBs;
};

struct InstanceDesc {
  std::string BLAS;
  int BLASIdx = -1;
  float Transform[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  uint32_t InstanceID = 0;
  uint8_t InstanceMask = 0xFF;
  uint32_t InstanceContributionToHitGroupIndex = 0;
  AccelerationStructureInstanceFlags Flags = InstanceFlagNone;
};

struct TLASDesc {
  std::string Name;
  uint32_t ArraySize = 1;
  // Outer vector has ArraySize entries (one per descriptor-array element);
  // inner vector lists the instances for that element. Mirrors
  // CPUBuffer::Data's ArraySize-driven layout.
  llvm::SmallVector<llvm::SmallVector<InstanceDesc>, 1> Instances;
};

struct AccelerationStructureDescs {
  llvm::SmallVector<BLASDesc, 1> BLAS;
  llvm::SmallVector<TLASDesc, 1> TLAS;
};

enum class HitGroupType { Triangles, Procedural };

struct HitGroup {
  std::string Name;
  HitGroupType Type = HitGroupType::Triangles;
  std::string ClosestHit;
  std::optional<std::string> AnyHit;
  std::optional<std::string> Intersection;
};

struct RayTracingPipelineConfig {
  uint32_t MaxTraceRecursionDepth = 1;
  uint32_t MaxPayloadSizeInBytes = 0;
  uint32_t MaxAttributeSizeInBytes = 8;
  std::optional<uint32_t> PipelineFlags;
};

struct SBTEntry {
  // For RayGen / Miss / Callable entries: the shader's Entry name.
  // For HitGroup entries: the HitGroup's Name.
  std::string ShaderName;
  // Optional per-record local-root data, laid out as the local root signature
  // describes. Not used during PR1 bring-up; reserved here so the schema is
  // stable when local root signatures land.
  llvm::SmallVector<uint8_t> LocalRootData;
};

struct ShaderBindingTableDesc {
  SBTEntry RayGen;
  llvm::SmallVector<SBTEntry> Miss;
  llvm::SmallVector<SBTEntry> HitGroup;
  llvm::SmallVector<SBTEntry> Callable;
};

inline uint32_t Resource::getArraySize() const {
  if (isSampler())
    return 1;
  if (isAccelerationStructure())
    return TLASPtr->ArraySize;
  return BufferPtr->ArraySize;
}

struct Pipeline {
  ShaderPipelineKind Kind;
  llvm::SmallVector<Shader> Shaders;
  RuntimeSettings Settings;
  FragmentShadingRate ShadingRate = FragmentShadingRate::Rate1x1;
  std::optional<StencilState> Stencil;

  IOBindings Bindings;
  llvm::SmallVector<PushConstantBlock> PushConstants;
  llvm::SmallVector<CPUBuffer> Buffers;
  llvm::SmallVector<YAMLSampler> Samplers;
  llvm::SmallVector<Result> Results;
  llvm::SmallVector<DescriptorSet> Sets;
  DispatchParametersSet DispatchParameters;
  AccelerationStructureDescs AccelStructs;
  std::optional<RayTracingPipelineConfig> RTConfig;
  llvm::SmallVector<HitGroup> HitGroups;
  std::optional<ShaderBindingTableDesc> SBT;

  uint32_t getVertexCount() const {
    if (DispatchParameters.VertexCount)
      return *DispatchParameters.VertexCount;

    assert(Bindings.VertexBufferPtr != nullptr &&
           "No VertexCount specified and no Vertex Buffer available to imply "
           "VertexCount from.");
    return Bindings.VertexBufferPtr->size() / Bindings.getVertexStride();
  }

  uint32_t getDescriptorCount() const {
    uint32_t DescriptorCount = 0;
    for (auto &D : Sets)
      DescriptorCount += D.Resources.size();
    return DescriptorCount;
  }

  uint32_t getDescriptorCountWithFlattenedArrays() const {
    uint32_t DescriptorCount = 0;
    for (auto &D : Sets)
      for (auto &R : D.Resources)
        DescriptorCount += R.getArraySize();
    return DescriptorCount;
  }

  CPUBuffer *getBuffer(llvm::StringRef Name) {
    for (auto &B : Buffers)
      if (Name == B.Name)
        return &B;
    return nullptr;
  }

  YAMLSampler *getSampler(llvm::StringRef Name) {
    for (auto &S : Samplers)
      if (Name == S.Name)
        return &S;
    return nullptr;
  }

  BLASDesc *getBLAS(llvm::StringRef Name) {
    for (auto &B : AccelStructs.BLAS)
      if (Name == B.Name)
        return &B;
    return nullptr;
  }

  TLASDesc *getTLAS(llvm::StringRef Name) {
    for (auto &T : AccelStructs.TLAS)
      if (Name == T.Name)
        return &T;
    return nullptr;
  }

  llvm::Error validatePipelineKind();
  llvm::Error validateDispatchParameters();

  bool isCompute() const { return Kind == ShaderPipelineKind::Compute; }
  bool isTraditionalRaster() const {
    return Kind == ShaderPipelineKind::TraditionalRaster;
  }
  bool isMeshShaderRaster() const {
    return Kind == ShaderPipelineKind::MeshShaderRaster;
  }
  bool isRaster() const {
    return isTraditionalRaster() || isMeshShaderRaster();
  }
  bool isRayTracing() const { return Kind == ShaderPipelineKind::RayTracing; }
};
} // namespace offloadtest

LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::DescriptorSet)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::Resource)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::CPUBuffer)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::YAMLSampler)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::Shader)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::dx::RootParameter)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::Result)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::VertexAttribute)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::Viewport)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::ScissorRect)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::SpecializationConstant)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::PushConstantBlock)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::PushConstantValue)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::DispatchParametersSet)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::TriangleGeometry)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::AABBGeometry)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::BLASDesc)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::InstanceDesc)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::TLASDesc)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::HitGroup)
LLVM_YAML_IS_SEQUENCE_VECTOR(offloadtest::SBTEntry)

namespace llvm {
namespace yaml {

template <> struct MappingTraits<offloadtest::Pipeline> {
  static void mapping(IO &I, offloadtest::Pipeline &P);
};

template <> struct MappingTraits<offloadtest::DescriptorSet> {
  static void mapping(IO &I, offloadtest::DescriptorSet &D);
};

template <> struct MappingTraits<offloadtest::CPUBuffer> {
  static void mapping(IO &I, offloadtest::CPUBuffer &R);
};

template <> struct MappingTraits<offloadtest::YAMLSampler> {
  static void mapping(IO &I, offloadtest::YAMLSampler &S);
};

template <> struct MappingTraits<offloadtest::Result> {
  static void mapping(IO &I, offloadtest::Result &R);
};

template <> struct MappingTraits<offloadtest::Resource> {
  static void mapping(IO &I, offloadtest::Resource &R);
};

template <> struct MappingTraits<offloadtest::DirectXBinding> {
  static void mapping(IO &I, offloadtest::DirectXBinding &B);
};

template <> struct MappingTraits<offloadtest::VulkanBinding> {
  static void mapping(IO &I, offloadtest::VulkanBinding &B);
};

template <> struct MappingTraits<offloadtest::IOBindings> {
  static void mapping(IO &I, offloadtest::IOBindings &B);
};

template <> struct MappingTraits<offloadtest::StencilState> {
  static void mapping(IO &I, offloadtest::StencilState &S);
};

template <> struct MappingTraits<offloadtest::Viewport> {
  static void mapping(IO &I, offloadtest::Viewport &V);
};

template <> struct MappingTraits<offloadtest::ScissorRect> {
  static void mapping(IO &I, offloadtest::ScissorRect &S);
};

template <> struct MappingTraits<offloadtest::PushConstantValue> {
  static void mapping(IO &I, offloadtest::PushConstantValue &B);
};

template <> struct MappingTraits<offloadtest::PushConstantBlock> {
  static void mapping(IO &I, offloadtest::PushConstantBlock &B);
};

template <> struct MappingTraits<offloadtest::DispatchParametersSet> {
  static void mapping(IO &I, offloadtest::DispatchParametersSet &B);
};

template <> struct MappingTraits<offloadtest::VertexAttribute> {
  static void mapping(IO &I, offloadtest::VertexAttribute &A);
};

template <> struct MappingTraits<offloadtest::OutputProperties> {
  static void mapping(IO &I, offloadtest::OutputProperties &P);
};

template <> struct MappingTraits<offloadtest::Shader> {
  static void mapping(IO &I, offloadtest::Shader &B);
};

template <> struct MappingTraits<offloadtest::dx::RootResource> {
  static void mapping(IO &I, offloadtest::dx::RootResource &R);
};

template <> struct MappingTraits<offloadtest::dx::RootParameter> {
  static void mapping(IO &I, offloadtest::dx::RootParameter &S);
};

template <> struct MappingTraits<offloadtest::dx::Settings> {
  static void mapping(IO &I, offloadtest::dx::Settings &S);
};

template <> struct MappingTraits<offloadtest::RuntimeSettings> {
  static void mapping(IO &I, offloadtest::RuntimeSettings &S);
};

template <> struct MappingTraits<offloadtest::SpecializationConstant> {
  static void mapping(IO &I, offloadtest::SpecializationConstant &C);
};

template <> struct MappingTraits<offloadtest::TriangleGeometry> {
  static void mapping(IO &I, offloadtest::TriangleGeometry &G);
};

template <> struct MappingTraits<offloadtest::AABBGeometry> {
  static void mapping(IO &I, offloadtest::AABBGeometry &G);
};

template <> struct MappingTraits<offloadtest::BLASDesc> {
  static void mapping(IO &I, offloadtest::BLASDesc &D);
};

template <> struct MappingTraits<offloadtest::InstanceDesc> {
  static void mapping(IO &I, offloadtest::InstanceDesc &D);
};

template <> struct MappingTraits<offloadtest::TLASDesc> {
  static void mapping(IO &I, offloadtest::TLASDesc &D);
};

template <> struct MappingTraits<offloadtest::AccelerationStructureDescs> {
  static void mapping(IO &I, offloadtest::AccelerationStructureDescs &D);
};

template <> struct MappingTraits<offloadtest::HitGroup> {
  static void mapping(IO &I, offloadtest::HitGroup &G);
};

template <> struct MappingTraits<offloadtest::RayTracingPipelineConfig> {
  static void mapping(IO &I, offloadtest::RayTracingPipelineConfig &C);
};

template <> struct MappingTraits<offloadtest::SBTEntry> {
  static void mapping(IO &I, offloadtest::SBTEntry &E);
};

template <> struct MappingTraits<offloadtest::ShaderBindingTableDesc> {
  static void mapping(IO &I, offloadtest::ShaderBindingTableDesc &S);
};

template <>
struct ScalarBitSetTraits<offloadtest::AccelerationStructureInstanceFlags> {
  static void bitset(IO &I,
                     offloadtest::AccelerationStructureInstanceFlags &V) {
#define BIT_CASE(Val) I.bitSetCase(V, #Val, offloadtest::Val)
    BIT_CASE(TriangleCullDisable);
    BIT_CASE(TriangleFrontCounterclockwise);
    BIT_CASE(ForceOpaque);
    BIT_CASE(ForceNonOpaque);
#undef BIT_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::Rule> {
  static void enumeration(IO &I, offloadtest::Rule &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::Rule::Val)
    ENUM_CASE(BufferExact);
    ENUM_CASE(BufferFloatULP);
    ENUM_CASE(BufferFloatEpsilon);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::DenormMode> {
  static void enumeration(IO &I, offloadtest::DenormMode &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::DenormMode::Val)
    ENUM_CASE(Any);
    ENUM_CASE(FTZ);
    ENUM_CASE(Preserve);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::FilterMode> {
  static void enumeration(IO &I, offloadtest::FilterMode &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::FilterMode::Val)
    ENUM_CASE(Nearest);
    ENUM_CASE(Linear);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::AddressMode> {
  static void enumeration(IO &I, offloadtest::AddressMode &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::AddressMode::Val)
    ENUM_CASE(Clamp);
    ENUM_CASE(Repeat);
    ENUM_CASE(Mirror);
    ENUM_CASE(Border);
    ENUM_CASE(MirrorOnce);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::CompareFunction> {
  static void enumeration(IO &I, offloadtest::CompareFunction &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::CompareFunction::Val)
    ENUM_CASE(Never);
    ENUM_CASE(Less);
    ENUM_CASE(Equal);
    ENUM_CASE(LessEqual);
    ENUM_CASE(Greater);
    ENUM_CASE(NotEqual);
    ENUM_CASE(GreaterEqual);
    ENUM_CASE(Always);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::SamplerKind> {
  static void enumeration(IO &I, offloadtest::SamplerKind &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::SamplerKind::Val)
    ENUM_CASE(Sampler);
    ENUM_CASE(SamplerComparison);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::DataFormat> {
  static void enumeration(IO &I, offloadtest::DataFormat &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::DataFormat::Val)
    ENUM_CASE(Hex8);
    ENUM_CASE(Hex16);
    ENUM_CASE(Hex32);
    ENUM_CASE(Hex64);
    ENUM_CASE(UInt16);
    ENUM_CASE(UInt32);
    ENUM_CASE(UInt64);
    ENUM_CASE(Int16);
    ENUM_CASE(Int32);
    ENUM_CASE(Int64);
    ENUM_CASE(Float16);
    ENUM_CASE(Float32);
    ENUM_CASE(Float64);
    ENUM_CASE(Depth32);
    ENUM_CASE(Bool);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::ResourceKind> {
  static void enumeration(IO &I, offloadtest::ResourceKind &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::ResourceKind::Val)
    ENUM_CASE(Buffer);
    ENUM_CASE(StructuredBuffer);
    ENUM_CASE(ByteAddressBuffer);
    ENUM_CASE(Texture1D);
    ENUM_CASE(RWTexture1D);
    ENUM_CASE(Texture1DArray);
    ENUM_CASE(RWTexture1DArray);
    ENUM_CASE(Texture2D);
    ENUM_CASE(RWBuffer);
    ENUM_CASE(RWStructuredBuffer);
    ENUM_CASE(RWByteAddressBuffer);
    ENUM_CASE(RWTexture2D);
    ENUM_CASE(ConstantBuffer);
    ENUM_CASE(Sampler);
    ENUM_CASE(SampledTexture2D);
    ENUM_CASE(AccelerationStructure);
    ENUM_CASE(Texture2DArray);
    ENUM_CASE(RWTexture2DArray);
    ENUM_CASE(Texture3D);
    ENUM_CASE(RWTexture3D);
    ENUM_CASE(TextureCube);
    ENUM_CASE(TextureCubeArray);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::Format> {
  static void enumeration(IO &I, offloadtest::Format &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::Format::Val)
    ENUM_CASE(R16Sint);
    ENUM_CASE(R16Uint);
    ENUM_CASE(RG16Sint);
    ENUM_CASE(RG16Uint);
    ENUM_CASE(RGBA16Sint);
    ENUM_CASE(RGBA16Uint);
    ENUM_CASE(R32Sint);
    ENUM_CASE(R32Uint);
    ENUM_CASE(R32Float);
    ENUM_CASE(RG32Sint);
    ENUM_CASE(RG32Uint);
    ENUM_CASE(RG32Float);
    ENUM_CASE(RGB32Float);
    ENUM_CASE(RGBA32Sint);
    ENUM_CASE(RGBA32Uint);
    ENUM_CASE(RGBA32Float);
    ENUM_CASE(R64Float);
    ENUM_CASE(RG64Float);
    ENUM_CASE(D32Float);
    ENUM_CASE(D32FloatS8Uint);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::IndexFormat> {
  static void enumeration(IO &I, offloadtest::IndexFormat &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::IndexFormat::Val)
    ENUM_CASE(Uint16);
    ENUM_CASE(Uint32);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::Stages> {
  static void enumeration(IO &I, offloadtest::Stages &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::Stages::Val)
    ENUM_CASE(Compute);
    ENUM_CASE(Vertex);
    ENUM_CASE(Hull);
    ENUM_CASE(Domain);
    ENUM_CASE(Geometry);
    ENUM_CASE(Pixel);
    ENUM_CASE(Amplification);
    ENUM_CASE(Mesh);
    ENUM_CASE(RayGeneration);
    ENUM_CASE(Miss);
    ENUM_CASE(ClosestHit);
    ENUM_CASE(AnyHit);
    ENUM_CASE(Intersection);
    ENUM_CASE(Callable);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::HitGroupType> {
  static void enumeration(IO &I, offloadtest::HitGroupType &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::HitGroupType::Val)
    ENUM_CASE(Triangles);
    ENUM_CASE(Procedural);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::PrimitiveTopology> {
  static void enumeration(IO &I, offloadtest::PrimitiveTopology &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::PrimitiveTopology::Val)
    ENUM_CASE(TriangleList);
    ENUM_CASE(PointList);
    ENUM_CASE(PatchList);
    ENUM_CASE(LineList);
#undef ENUM_CASE
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::FragmentShadingRate> {
  static void enumeration(IO &I, offloadtest::FragmentShadingRate &V) {
    I.enumCase(V, "1x1", offloadtest::FragmentShadingRate::Rate1x1);
    I.enumCase(V, "1x2", offloadtest::FragmentShadingRate::Rate1x2);
    I.enumCase(V, "2x1", offloadtest::FragmentShadingRate::Rate2x1);
    I.enumCase(V, "2x2", offloadtest::FragmentShadingRate::Rate2x2);
    I.enumCase(V, "2x4", offloadtest::FragmentShadingRate::Rate2x4);
    I.enumCase(V, "4x2", offloadtest::FragmentShadingRate::Rate4x2);
    I.enumCase(V, "4x4", offloadtest::FragmentShadingRate::Rate4x4);
  }
};

template <> struct ScalarEnumerationTraits<offloadtest::dx::RootParamKind> {
  static void enumeration(IO &I, offloadtest::dx::RootParamKind &V) {
#define ENUM_CASE(Val) I.enumCase(V, #Val, offloadtest::dx::RootParamKind::Val)
    ENUM_CASE(Constant);
    ENUM_CASE(DescriptorTable);
    ENUM_CASE(RootDescriptor);
#undef ENUM_CASE
  }
};

template <typename T> struct SequenceTraits<SmallVector<SmallVector<T>>> {
  static size_t size(IO & /*Io*/, SmallVector<SmallVector<T>> &Seq) {
    return Seq.size();
  }

  static SmallVector<T> &element(IO & /*Io*/, SmallVector<SmallVector<T>> &Seq,
                                 size_t Index) {
    if (Index >= Seq.size())
      Seq.resize(Index + 1);
    return Seq[Index];
  }
};

template <typename T> struct SequenceTraits<SmallVector<MutableArrayRef<T>>> {
  static size_t size(IO & /*Io*/, SmallVector<MutableArrayRef<T>> &Seq) {
    return Seq.size();
  }

  static MutableArrayRef<T> &
  element(IO & /*Io*/, SmallVector<MutableArrayRef<T>> &Seq, size_t Index) {
    assert(Index < Seq.size());
    return Seq[Index];
  }
};

} // namespace yaml
} // namespace llvm

#endif // OFFLOADTEST_SUPPORT_PIPELINE_H
