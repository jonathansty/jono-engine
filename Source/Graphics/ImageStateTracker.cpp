#include "graphics.pch.h"
#include "ImageStateTracker.h"

namespace Graphics
{

void ImageStateTracker::require(gfx::ICommandBuffer& cmd, gfx::ImageHandle const& image, gfx::ImageLayout layout)
{
    if (!image)
    {
        return;
    }

    auto const it = m_layouts.try_emplace(image.get(), gfx::ImageLayout::Undefined).first;
    gfx::ImageLayout const old_layout = it->second;
    if (old_layout == layout)
    {
        return;
    }

    // The RHI derives stages/access from the two layouts and the image's full aspect, for all mips and layers.
    cmd.transition(image, old_layout, layout);
    it->second = layout;
}

void ImageStateTracker::require(gfx::ICommandBuffer& cmd, std::initializer_list<Requirement> requirements)
{
    // Each transition goes through ICommandBuffer::transition, which picks the aspect from the image format.
    // Batching into one pipeline_barrier would need that aspect logic duplicated here.
    for (Requirement const& requirement : requirements)
    {
        if (requirement.image)
        {
            require(cmd, *requirement.image, requirement.layout);
        }
    }
}

void ImageStateTracker::set_layout(gfx::ImageHandle const& image, gfx::ImageLayout layout)
{
    if (image)
    {
        m_layouts[image.get()] = layout;
    }
}

gfx::ImageLayout ImageStateTracker::get_layout(gfx::ImageHandle const& image) const
{
    if (!image)
    {
        return gfx::ImageLayout::Undefined;
    }

    auto const it = m_layouts.find(image.get());
    return it != m_layouts.end() ? it->second : gfx::ImageLayout::Undefined;
}

void ImageStateTracker::forget(gfx::IRHIImage const* image)
{
    m_layouts.erase(image);
}

} // namespace Graphics
