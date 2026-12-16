#include "engine.pch.h" // for compiler

#include "Bitmap.h"
#include "GameEngine.h"

#include "core/ResourceLoader.h"
#include "core/TextureResource.h"

#if FEATURE_D2D
//---------------------------
// Bitmap methods
//---------------------------
// Load an Bitmap using a filename
Bitmap::Bitmap()
  : m_opacity(1.0)
{
}

Bitmap::~Bitmap()
{
}

unique_ptr<Bitmap> Bitmap::load(string const& filename)
{
    std::string path = get_global_context()->m_platform_io->resolve_path(filename);

    auto bmp = make_unique<Bitmap>();
    bmp->m_file_name = path;

    TextureInitParameters params{ path, true };
    bmp->m_resource = ResourceLoader::instance()->load<TextureHandle>(params, false, true);

    // for now we don't support async bitmap loading and we assume in our rendering that bitmaps are always loaded and ready to render
    LOG_WARNING(IO, "Bitmap sync load!");

    return bmp;
}

GraphicsResourceHandle Bitmap::get_srv() const
{
    return m_resource->get()->get_srv();
}

int Bitmap::get_width() const
{
    return m_resource->get()->get_width();
}

int Bitmap::get_height() const
{
    return m_resource->get()->get_height();
}

double Bitmap::get_opacity() const
{
    return m_opacity;
}

void Bitmap::set_opacity(double opacity)
{
    m_opacity = opacity;
}

void Bitmap::set_transparency_color(u32 transparent_color)
{
    UNREFERENCED_PARAMETER(transparent_color);
    ASSERTMSG(false, "Not implemented.");
}

string Bitmap::get_file_name()
{
    return m_file_name;
}

#endif