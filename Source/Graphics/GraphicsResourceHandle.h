#pragma once

#include <stdint.h>

enum class GraphicsResourceType : uint8_t
{
    Texture,
    Buffer,
    ShaderResourceView,
    DepthStencilView,
    UnorderedAccessView,
    RenderTargetView,
    InputLayout,
    SamplerState,
    RasterizerState,
    BlendState,
    DepthStencilState,
    Max
};
static_assert(static_cast<uint8_t>(GraphicsResourceType::Max) < 16);

struct GraphicsResourceHandle
{
    GraphicsResourceHandle(uint64_t hash)
      : hash(hash)
    {
    }

    GraphicsResourceHandle(GraphicsResourceType type, uint16_t gen, uint64_t id)
      : hash(0)
    {
        data.gen = gen;
        data.id = static_cast<uint32_t>(id);
        data.type = type;
    }

    GraphicsResourceHandle()
      : hash(static_cast<uint64_t>(-1))
    {
    }

    static GraphicsResourceHandle const& invalid()
    {
        static GraphicsResourceHandle const s_invalid = GraphicsResourceHandle();
        return s_invalid;
    }

    bool is_valid() const { return *this != invalid(); }

    operator bool() const
    {
        return is_valid();
    }

    bool operator==(GraphicsResourceHandle const& rhs) const { return hash == rhs.hash; }

    GraphicsResourceType get_type() const { return data.type; }

    union
    {
        uint64_t hash;
        struct
        {
            GraphicsResourceType type : 4;
            uint16_t gen : 16;
            uint32_t id : 32;
        } data;
    };
};

struct SwapchainHandle : public GraphicsResourceHandle
{
    SwapchainHandle(uint64_t hash)
      : hash(hash)
    {
    }

    SwapchainHandle(uint16_t gen, uint64_t id)
      : hash(0)
    {
        data.gen = gen;
        data.id = static_cast<uint32_t>(id);
    }

    SwapchainHandle()
      : hash(static_cast<uint64_t>(-1))
    {
    }

    static SwapchainHandle const& invalid()
    {
        static SwapchainHandle const s_invalid = SwapchainHandle();
        return s_invalid;
    }

    bool is_valid() const { return *this != invalid(); }

    operator bool() const
    {
        return is_valid();
    }

    bool operator==(SwapchainHandle const& rhs) const { return hash == rhs.hash; }

    union
    {
        uint64_t hash;
        struct
        {
            uint32_t gen : 32;
            uint32_t id : 32;
        } data;
    };
};
