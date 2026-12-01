#pragma once
#include "ResourceLoader.h"

class Material;
using MaterialRef = std::shared_ptr<class MaterialHandle>;

// Material initialization parameters
struct MaterialInitParameters
{
    enum class LoadType
    {
        FromFile,
        FromMemory
    };
    LoadType load_type = LoadType::FromFile;

    std::string name;

    bool double_sided = false;

    // Textures
    enum class TextureType : u32
    {
        Albedo,
        MetalnessRoughness,
        Normal,
        AO,
        Emissive,
        Count,
    };

    std::array<std::string, static_cast<std::size_t>(TextureType::Count)> texture_paths;

    std::string to_string() const;
};

namespace std
{

template <>
struct hash<MaterialInitParameters>
{
    std::size_t operator()(MaterialInitParameters const& obj) const
    {
        u32 hash = 0;
        hash = Hash::fnv1a(obj.name, hash);
        hash = Hash::fnv1a(obj.double_sided, hash);
        for (auto const& p : obj.texture_paths)
        {
            hash = Hash::fnv1a(p, hash);
        }
        return std::size_t(hash);
    }
};
} // namespace std

class MaterialHandle final : public TCachedResource<Material, MaterialInitParameters>
{
public:
    MaterialHandle(MaterialInitParameters params)
      : TCachedResource(params)
    {
    }
    ~MaterialHandle() override = default;

    bool load(enki::ITaskSet* parent) override;
};
