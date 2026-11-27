#include "engine.pch.h"
#include "EngineCfg.h"

#include "CommandLine.h"
#include "Types/FileStream.h"

REGISTER_TYPE("/Types/Core/EngineCfg", EngineCfg);
REGISTER_TYPE("/Types/Core/GraphicsSettings", GraphicsSettings);

SERIALIZE_FN(EngineCfg)
{
    file_stream->read_property<bool>("UseD2D", use_d2d);
    file_stream->read_property<bool>("UseD2DAA", use_d2d_aa);
    file_stream->read_property<bool>("UseD3D", use_d3d);
    file_stream->read_property<MSAAMode>("MSAA", msaa);
    file_stream->read_property<f64>("MaxFrametime", max_frametime);
    file_stream->read_property<GraphicsSettings>("GraphicsSettings", graphics_settings);
    reinterpret_cast<YamlStream*>(file_stream)->read_container<u32>("Values", values);
}

SERIALIZE_FN(GraphicsSettings)
{
    file_stream->read_property<u32>("Foo", foo);
}
