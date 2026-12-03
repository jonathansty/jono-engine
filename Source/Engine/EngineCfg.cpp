#include "engine.pch.h"
#include "EngineCfg.h"

#include "CommandLine.h"
#include "Types/FileStream.h"

REGISTER_TYPE_WITH_FIELDS("/Types/Core/GraphicsSettings", GraphicsSettings, [](TypeBuilder<GraphicsSettings>& builder)
    {
        builder.field("Foo", &GraphicsSettings::foo);
    });

REGISTER_TYPE_WITH_FIELDS("/Types/Core/EngineCfg", EngineCfg, [](TypeBuilder<EngineCfg>& builder)
    {
        builder.field("UseD2D", &EngineCfg::use_d2d)
            .field("UseD2DAA", &EngineCfg::use_d2d_aa)
            .field("UseD3D", &EngineCfg::use_d3d)
            .field("MSAA", &EngineCfg::msaa)
            .field("MaxFrametime", &EngineCfg::max_frametime)
            .field("MaxFrameLatency", &EngineCfg::max_frame_latency)
            .field("GraphicsSettings", &EngineCfg::graphics_settings);
    });

SERIALIZE_FN(EngineCfg)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
    reinterpret_cast<YamlStream*>(file_stream)->read_container<u32>("Values", values);
}

SERIALIZE_FN(GraphicsSettings)
{
    TypeManager::serialize_fields(get_static_type(), file_stream, this);
}
