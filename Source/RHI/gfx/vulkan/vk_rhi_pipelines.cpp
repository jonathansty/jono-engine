#include "rhi.pch.h"
#include "vk_rhi.h"

#include <SDL.h>
#include <SDL_vulkan.h>

#include "gfx/rhi.h"
#include "gfx/gfx_types.h"
#include "gfx/shader_cache.h"
#include "gfx/pipeline_registry.h"
#include "rhi_core/core_helpers.h"

#include "vk_rhi_types.h"
#include "vk_rhi_internal.h"
#include "vk_swapchain.h"
#include "vk_command_buffer.h"
#include "gfx/spirv_reflect_lite.h"

namespace gfx
{

BindGroupHandle VulkanRHI::create_bind_group(BindGroupCreateInfo const& create_info)
{
    return create_resource<VulkanBindGroupRHI>(create_info);
}

// Appends the descriptor infos for one binding: its samplers for BindGroupType::Sampler, its images otherwise.
static void append_image_infos(BindGroupBinding const& binding, std::vector<vk::DescriptorImageInfo>& out)
{
    if (binding.type == BindGroupType::Sampler)
    {
        out.append_range(binding.samplers | std::ranges::views::transform([](SamplerHandle const& handle) {
            return vk::DescriptorImageInfo{ .sampler = cast_to<VulkanSamplerRHI>(handle)->get() };
        }));
        return;
    }

    out.append_range(binding.images | std::ranges::views::transform([&binding](ImageHandle const& handle) {
        return cast_to<VulkanImageRHI>(handle)->get_descriptor_info(binding.type);
    }));
}

void VulkanRHI::update_bind_group(BindGroupHandle const& bind_group, uint32_t dst_binding, std::vector<BindGroupBinding> bindings)
{
    auto vk_bindgroup = cast_to<VulkanBindGroupRHI>(bind_group);

    // Update inline
    {
        std::vector<vk::DescriptorImageInfo> image_infos;
        std::vector<vk::DescriptorBufferInfo> buffer_infos;

        std::vector<vk::WriteDescriptorSet> writes;
        for (auto const& binding : bindings)
        {
            uint32_t img_offset = image_infos.size();
            append_image_infos(binding, image_infos);

            uint32_t buff_offset = buffer_infos.size();
            if (binding.buffer)
            {
                vk::DescriptorBufferInfo buffer_info = cast_to<VulkanBufferRHI>(binding.buffer)->get_descriptor_info();
                buffer_infos.push_back(buffer_info);
            }

            writes.push_back(vk::WriteDescriptorSet{
                .dstSet = vk_bindgroup->get(),
                .dstBinding = dst_binding,
                .descriptorCount = (uint32_t)binding.count,
                .descriptorType = rhi_flag_convert<vk::DescriptorType>(binding.type),
                .pImageInfo = image_infos.data() + img_offset,
                .pBufferInfo = buffer_infos.data() + buff_offset
            });
        }
        m_device.updateDescriptorSets(writes, {});
    }
}

void VulkanRHI::write_resource_descriptors(ArrayProxy<ResourceDescriptorWrite> writes)
{
    auto const& heap_props = m_device_properties.descriptor_heap;

    // The resource infos point into these, so reserve up front: a reallocation would leave dangling pointers.
    std::vector<vk::ImageDescriptorInfoEXT> image_infos;
    std::vector<vk::DeviceAddressRangeEXT> address_ranges;
    std::vector<vk::ResourceDescriptorInfoEXT> resource_infos;
    std::vector<vk::HostAddressRangeEXT> destinations;
    image_infos.reserve(writes.size());
    address_ranges.reserve(writes.size());
    resource_infos.reserve(writes.size());
    destinations.reserve(writes.size());

    // Samplers go through their own call (vkWriteSamplerDescriptorsEXT), which takes sampler create infos.
    std::vector<vk::SamplerCreateInfo> sampler_infos;
    std::vector<vk::HostAddressRangeEXT> sampler_destinations;

    for (ResourceDescriptorWrite const& write : writes)
    {
        if (write.type == BindGroupType::Sampler)
        {
            assert(write.sampler);
            uint8_t* heap_ptr = cast_to<VulkanBufferRHI>(write.heap)->get_mapped_ptr();
            assert(heap_ptr && "Descriptor heap buffer must be created with BufferAllocationBits::CreateMapped.");

            sampler_infos.push_back(cast_to<VulkanSamplerRHI>(write.sampler)->get_create_info());
            sampler_destinations.push_back(vk::HostAddressRangeEXT{
                .address = heap_ptr + write.heap_offset,
                .size = heap_props.sampler_descriptor_size,
            });
            continue;
        }

        vk::ResourceDescriptorInfoEXT info{ .type = rhi_flag_convert<vk::DescriptorType>(write.type) };
        uint64_t descriptor_size = 0;

        switch (write.type)
        {
        case BindGroupType::SampledImage:
        case BindGroupType::StorageImage:
        {
            assert(write.image);
            image_infos.push_back(vk::ImageDescriptorInfoEXT{
                .pView = &cast_to<VulkanImageRHI>(write.image)->get_view_create_info(write.type),
                // Same layouts as the descriptor set path (VulkanImageRHI::get_descriptor_info).
                .layout = write.type == BindGroupType::StorageImage ? vk::ImageLayout::eGeneral : vk::ImageLayout::eShaderReadOnlyOptimal,
            });
            info.data.pImage = &image_infos.back();
            descriptor_size = heap_props.image_descriptor_size;
            break;
        }
        case BindGroupType::UniformBuffer:
        case BindGroupType::StorageBuffer:
        {
            assert(write.buffer);
            uint64_t const buffer_size = cast_to<VulkanBufferRHI>(write.buffer)->get_descriptor_info().range;
            assert(write.buffer_offset < buffer_size);
            address_ranges.push_back(vk::DeviceAddressRangeEXT{
                .address = get_gpu_address(write.buffer) + write.buffer_offset,
                .size = write.buffer_size ? write.buffer_size : buffer_size - write.buffer_offset,
            });
            info.data.pAddressRange = &address_ranges.back();
            descriptor_size = heap_props.buffer_descriptor_size;
            break;
        }
        default:
            assert(false && "Descriptor type can't be written into a resource heap.");
            continue;
        }

        // #TODO: Tech debt. Descriptors are written straight into the mapped heap, so the heap must live in
        // CPU-mappable memory, which can be slower for the GPU to read without ReBAR. The faster option is a GPU-only
        // heap: write into a CPU scratch buffer, then copy_buffer into the heap with a barrier
        // (Copy/TransferWrite -> shader stages/RESOURCE_HEAP_READ). Revisit if profiling shows slow heap reads.
        uint8_t* heap_ptr = cast_to<VulkanBufferRHI>(write.heap)->get_mapped_ptr();
        assert(heap_ptr && "Descriptor heap buffer must be created with BufferAllocationBits::CreateMapped.");

        resource_infos.push_back(info);
        destinations.push_back(vk::HostAddressRangeEXT{
            .address = heap_ptr + write.heap_offset,
            .size = descriptor_size,
        });
    }

    if (!resource_infos.empty())
    {
        chk(m_device.writeResourceDescriptorsEXT((uint32_t)resource_infos.size(), resource_infos.data(), destinations.data()));
    }
    if (!sampler_infos.empty())
    {
        chk(m_device.writeSamplerDescriptorsEXT((uint32_t)sampler_infos.size(), sampler_infos.data(), sampler_destinations.data()));
    }
}

void VulkanRHI::destroy(BindGroupHandle const& bind_group)
{
    cast_to<VulkanBindGroupRHI>(bind_group)->destroy();
}

PipelineHandle VulkanRHI::create_pipeline(PipelineDesc const& create_info)
{
    if (create_info.cs_shader.is_valid() && (create_info.vs_shader.is_valid() || create_info.ps_shader.is_valid()))
    {
        Log::error(LogCategory::RHI, "Invalid pipeline creation info: Compute shader cannot be used with vertex or pixel shader.");
        return nullptr;
    }

    PipelineHandle pipeline = create_info.cs_shader.is_valid() ? create_compute(create_info) : create_graphics(create_info);

    // Registered even if it failed to build, so a shader reload can fix it.
    PipelineRegistry::get().register_pipeline(pipeline, create_info);
    return pipeline;
}

bool VulkanRHI::recreate_pipeline(PipelineHandle const& pipeline, PipelineDesc const& desc)
{
    // Layouts are kept: bind groups were made against them (docs/pipelines.md, 1b).
    return cast_to<VulkanPipelineRHI>(pipeline)->recreate(desc, true);
}

void VulkanRHI::destroy(PipelineHandle const& handle)
{
    PipelineRegistry::get().unregister_pipeline(handle);
    cast_to<VulkanPipelineRHI>(handle)->destroy();
}

void VulkanPipelineRHI::create(PipelineDesc const& create_info)
{
    Stopwatch timer;

    // Only create layouts if not using the resource heap
    if(!create_info.use_resource_heap)
        create_layouts(create_info);

    Log::verbose(LogCategory::RHI, "Pipeline \"{}\" layouts created in {:.2f} ms",
        create_info.debug_name.empty() ? "unspecified" : create_info.debug_name, timer.elapsed_ms());

    m_pipeline = build_pipeline(create_info);
}

bool VulkanPipelineRHI::recreate(PipelineDesc const& create_info, bool keep_layout)
{
    auto device = VulkanRHI::get()->get_device();

    if (!keep_layout)
    {
        destroy();
        create(create_info);
        return bool(m_pipeline);
    }

    // A pipeline whose first build failed early may have no layouts yet.
    if (!m_pipeline_layout)
    {
        create_layouts(create_info);
    }

    // Build the new one first, so a failed rebuild leaves the old pipeline in place.
    vk::Pipeline new_pipeline = build_pipeline(create_info);
    if (!new_pipeline)
    {
        Log::error(LogCategory::RHI, "Pipeline \"{}\" not recreated, keeping the old one",
            create_info.debug_name.empty() ? "unspecified" : create_info.debug_name);
        return false;
    }

    // Allowed only once no submitted work uses the old pipeline (VUID-vkDestroyPipeline-pipeline-00765).
    // Destroying a null pipeline (first build failed) is allowed.
    device.destroyPipeline(m_pipeline);
    m_pipeline = new_pipeline;
    return true;
}

void VulkanPipelineRHI::destroy()
{
    auto device = VulkanRHI::get()->get_device();
    device.destroyPipeline(m_pipeline);
    device.destroyPipelineLayout(m_pipeline_layout);
    device.destroyDescriptorSetLayout(m_descriptor_layout);

    m_pipeline = nullptr;
    m_pipeline_layout = nullptr;
    m_descriptor_layout = nullptr;
}

// Merges the set 0 bindings of every shader stage of the desc into one binding list, OR-ing the stage flags.
static std::vector<vk::DescriptorSetLayoutBinding> reflect_push_bindings(PipelineDesc const& desc)
{
    std::vector<vk::DescriptorSetLayoutBinding> merged;
    for (ShaderHandle handle : { desc.vs_shader, desc.ps_shader, desc.cs_shader })
    {
        if (!handle.is_valid())
            continue;

        SpirvReflection reflection;
        if (!reflect_spirv(ShaderCache::get().get_spirv(handle), reflection))
        {
            Log::error(LogCategory::RHI, "Pipeline \"{}\": could not reflect SPIR-V of {}", desc.debug_name, ShaderCache::get().describe(handle));
            continue;
        }

        for (SpirvDescriptorBinding const& binding : reflection.bindings)
        {
            if (binding.set != 0)
            {
                Log::warning(LogCategory::RHI, "Pipeline \"{}\": ignoring binding {} in set {}, push descriptors only use set 0", desc.debug_name, binding.binding, binding.set);
                continue;
            }

            vk::DescriptorType const type = rhi_flag_convert<vk::DescriptorType>(binding.type);
            vk::ShaderStageFlags const stages = rhi_flag_convert<vk::ShaderStageFlags>(binding.stages);
            auto existing = std::ranges::find(merged, binding.binding, &vk::DescriptorSetLayoutBinding::binding);
            if (existing == merged.end())
            {
                merged.push_back(vk::DescriptorSetLayoutBinding{
                    .binding = binding.binding,
                    .descriptorType = type,
                    .descriptorCount = std::max(binding.count, 1u),
                    .stageFlags = stages,
                });
                continue;
            }

            if (existing->descriptorType != type)
                Log::error(LogCategory::RHI, "Pipeline \"{}\": binding {} has different descriptor types across stages", desc.debug_name, binding.binding);
            existing->descriptorCount = std::max(existing->descriptorCount, std::max(binding.count, 1u));
            existing->stageFlags |= stages;
        }
    }
    std::ranges::sort(merged, {}, &vk::DescriptorSetLayoutBinding::binding);
    return merged;
}

void VulkanPipelineRHI::create_layouts(PipelineDesc const& create_info)
{
    auto device = VulkanRHI::get()->get_device();

    // Create a descriptor set layout
    std::vector<vk::DescriptorSetLayoutBinding> bindings;
    std::vector<vk::DescriptorBindingFlags> flags;

    // Push descriptor pipelines take their set 0 layout from the shaders instead of bind_groups.
    static const std::vector<PipelineBindGroup> no_bind_groups;
    m_push_binding_mask = 0;
    if (create_info.use_push_descriptors)
    {
        bindings = reflect_push_bindings(create_info);
        flags.assign(bindings.size(), vk::DescriptorBindingFlags{});

        for (vk::DescriptorSetLayoutBinding const& binding : bindings)
        {
            assert(binding.binding < 64 && "push descriptor binding index must fit in the 64-bit mask");
            m_push_binding_mask |= uint64_t(1) << binding.binding;
        }
    }
    for (auto const& bind_group : create_info.use_push_descriptors ? no_bind_groups : create_info.bind_groups)
    {
        // Translate the shader stages
        vk::DescriptorType descriptor_type = rhi_flag_convert<vk::DescriptorType>(bind_group.type);

        bindings.push_back(vk::DescriptorSetLayoutBinding{
            .binding = bind_group.binding,
            .descriptorType = descriptor_type,
            .descriptorCount = bind_group.count,
            .stageFlags = rhi_flag_convert<vk::ShaderStageFlags>(bind_group.stages),
            });

        vk::DescriptorBindingFlags current_flags = {};
        if (bind_group.is_variable)
        {
            current_flags |= vk::DescriptorBindingFlagBits::eVariableDescriptorCount;
        }
        flags.push_back(current_flags);
    }

    vk::StructureChain<vk::DescriptorSetLayoutCreateInfo, vk::DescriptorSetLayoutBindingFlagsCreateInfo> desc_layout_ci =
    {
        {
            .flags = create_info.use_push_descriptors ? vk::DescriptorSetLayoutCreateFlagBits::ePushDescriptor : vk::DescriptorSetLayoutCreateFlags{},
            .bindingCount = static_cast<uint32_t>(bindings.size()),
            .pBindings = bindings.data()
        },
        {
            .bindingCount = static_cast<uint32_t>(flags.size()),
            .pBindingFlags = flags.data()
        }
    };

    m_descriptor_layout = chk(device.createDescriptorSetLayout(desc_layout_ci.get<vk::DescriptorSetLayoutCreateInfo>()));

    std::vector<vk::PushConstantRange> push_constant_ranges;

    // Convert the push constants into something vulkan understands
    for (auto push_constant : create_info.push_constants)
    {
        push_constant_ranges.push_back(vk::PushConstantRange{
            .stageFlags = rhi_flag_convert<vk::ShaderStageFlags>(push_constant.stages),
            .offset = push_constant.offset,
            .size = push_constant.size
        });
    }

    // Set up the pipeline layout
    vk::PipelineLayoutCreateInfo pipeline_layout_ci{
        .setLayoutCount = 1,
        .pSetLayouts = &m_descriptor_layout,
        .pushConstantRangeCount = static_cast<uint32_t>(push_constant_ranges.size()),
        .pPushConstantRanges = push_constant_ranges.data()
    };
    m_pipeline_layout = chk(device.createPipelineLayout(pipeline_layout_ci));
}

vk::Pipeline VulkanGraphicsPipelineRHI::build_pipeline(PipelineDesc const& create_info)
{
#if _DEBUG
    // In debug we break here so we can easily diagnose missing debug names.
    assert(!create_info.debug_name.empty());
#endif

    auto device = VulkanRHI::get()->get_device();

    Stopwatch total_timer;
    double module_ms = 0.0;

    // The SPIR-V was compiled when the shader was registered with the ShaderCache.
    auto load_shadermodule = [device, &module_ms](ShaderHandle handle) -> vk::ShaderModule
    {
        std::span<const uint32_t> spirv = ShaderCache::get().get_spirv(handle);
        if (spirv.empty())
        {
            Log::error(LogCategory::RHI, "No SPIR-V for shader {} (not registered, or it failed to compile)", ShaderCache::get().describe(handle));
            return nullptr;
        }

        Stopwatch timer;
        vk::ShaderModuleCreateInfo shader_module_ci{
            .codeSize = spirv.size_bytes(),
            .pCode = spirv.data()
        };
        vk::ShaderModule module = chk(device.createShaderModule(shader_module_ci));
        module_ms += timer.elapsed_ms();
        return module;
    };

    auto vs_module = load_shadermodule(create_info.vs_shader);
    vk::ShaderModule ps_module = create_info.ps_shader.is_valid() ? load_shadermodule(create_info.ps_shader) : nullptr;
    if (!vs_module || (create_info.ps_shader.is_valid() && !ps_module))
    {
        // Destroying a null module is allowed, so no need to check which one failed.
        device.destroyShaderModule(vs_module);
        device.destroyShaderModule(ps_module);
        Log::error(LogCategory::RHI, "Graphics pipeline \"{}\" not created: missing shader module",
            create_info.debug_name.empty() ? "unspecified" : create_info.debug_name);
        return nullptr;
    }

    // Covers filling in the pipeline state (the layouts already exist).
    Stopwatch setup_timer;

    Log::info(LogCategory::RHI, "Shader pipeline shaders loaded.");
    Log::info(LogCategory::RHI, "\tPS: {}", create_info.ps_shader.is_valid() ? ShaderCache::get().describe(create_info.ps_shader) : "none");
    Log::info(LogCategory::RHI, "\tVS: {}", ShaderCache::get().describe(create_info.vs_shader));

    // Default layout is gfx::Vertex in binding 0; a pipeline can pass its own in vertex_layout / vertex_bindings.
    std::vector<vk::VertexInputBindingDescription> vertex_bindings{
        { .binding = 0, .stride = sizeof(Vertex), .inputRate = vk::VertexInputRate::eVertex },
    };

    std::vector<vk::VertexInputAttributeDescription> vertex_attributes{
        {.location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat },
        {.location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(Vertex, normal) },
        {.location = 2, .binding = 0, .format = vk::Format::eR32G32Sfloat, .offset = offsetof(Vertex, uv) },
        {.location = 3, .binding = 0, .format = vk::Format::eR32G32B32A32Sfloat, .offset = offsetof(Vertex, color) },
        {.location = 4, .binding = 0, .format = vk::Format::eR32G32B32A32Sfloat, .offset = offsetof(Vertex, tangent) },
    };

    if (!create_info.vertex_layout.attributes.empty())
    {
        vertex_bindings[0].stride = create_info.vertex_layout.stride;
        vertex_attributes = create_info.vertex_layout.attributes
            | std::ranges::views::transform([](VertexAttribute const& attribute) {
                return vk::VertexInputAttributeDescription{
                    .location = attribute.location,
                    .binding = attribute.binding,
                    .format = rhi_flag_convert<vk::Format>(attribute.format),
                    .offset = attribute.offset
                };
            })
            | std::ranges::to<std::vector<vk::VertexInputAttributeDescription>>();
    }

    if (!create_info.vertex_bindings.empty())
    {
        vertex_bindings = create_info.vertex_bindings
            | std::ranges::views::transform([](VertexBinding const& binding) {
                return vk::VertexInputBindingDescription{
                    .binding = binding.binding,
                    .stride = binding.stride,
                    .inputRate = binding.input_rate == VertexInputRate::Instance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex,
                };
            })
            | std::ranges::to<std::vector<vk::VertexInputBindingDescription>>();
    }

    vk::PipelineVertexInputStateCreateInfo vertex_input_state_ci{
        .vertexBindingDescriptionCount   = create_info.use_vertex_inputs ? static_cast<uint32_t>(vertex_bindings.size()) : 0,
        .pVertexBindingDescriptions      = create_info.use_vertex_inputs ? vertex_bindings.data() : nullptr,
        .vertexAttributeDescriptionCount = create_info.use_vertex_inputs ? static_cast<uint32_t>(vertex_attributes.size()) : 0,
        .pVertexAttributeDescriptions    = create_info.use_vertex_inputs ? vertex_attributes.data() : nullptr
    };

    vk::PrimitiveTopology topology = vk::PrimitiveTopology::eTriangleList;
    switch (create_info.topology)
    {
    case PrimitiveTopology::LineList:  topology = vk::PrimitiveTopology::eLineList; break;
    case PrimitiveTopology::PointList: topology = vk::PrimitiveTopology::ePointList; break;
    default: break;
    }
    vk::PipelineInputAssemblyStateCreateInfo input_assembly_state_ci{
        .topology = topology,
    };

    std::vector<vk::PipelineShaderStageCreateInfo> shader_stages{
        {
            .stage = vk::ShaderStageFlagBits::eVertex,
            .module = vs_module,
            .pName = "main"
        },
    };
    if (ps_module)
    {
        shader_stages.push_back({
            .stage = vk::ShaderStageFlagBits::eFragment,
            .module = ps_module,
            .pName = "main"
        });
    }

    vk::PipelineViewportStateCreateInfo viewport_state_ci{
        .viewportCount = 1,
        .scissorCount = 1
    };

    std::vector<vk::DynamicState> dynamic_states{ vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    vk::PipelineDynamicStateCreateInfo dynamic_state_ci{
        .dynamicStateCount = (uint32_t)dynamic_states.size(),
        .pDynamicStates = dynamic_states.data()
    };

    vk::PipelineDepthStencilStateCreateInfo depth_stencil_state_ci{
        .depthTestEnable = create_info.do_depth_test ? VK_TRUE : VK_FALSE,
        .depthWriteEnable = create_info.do_depth_write ? VK_TRUE : VK_FALSE,
        .depthCompareOp = rhi_flag_convert<vk::CompareOp>(create_info.depth_compare_op)
    };

    auto color_attachment_formats = create_info.attachments.color_formats
        | std::ranges::views::transform([](ColorFormat format) { return rhi_flag_convert<vk::Format>(format); })
        | std::ranges::to<std::vector<vk::Format>>();

    vk::PipelineCreateFlags2 flags;
    if (create_info.use_resource_heap)
    {
        flags |= vk::PipelineCreateFlagBits2::eDescriptorHeapEXT;
    }

    vk::PipelineCreateFlags2CreateInfo flags_create_info{
        .pNext = nullptr,
        .flags = flags
    };
    vk::PipelineRenderingCreateInfo rendering_ci{
        // Only chained for heap pipelines, so other pipelines keep their pre-heap create info.
        .pNext = create_info.use_resource_heap ? &flags_create_info : nullptr,
        .colorAttachmentCount = static_cast<uint32_t>(color_attachment_formats.size()),
        .pColorAttachmentFormats = color_attachment_formats.data(),
        .depthAttachmentFormat = rhi_flag_convert<vk::Format>(create_info.attachments.depth_format)
    };


    BlendPreset blend_preset = create_info.blend_preset;
    if (create_info.do_alpha_blend && blend_preset == BlendPreset::Opaque)
        blend_preset = BlendPreset::Alpha;

    std::vector<vk::PipelineColorBlendAttachmentState> blend_attachments(color_attachment_formats.size());
    for (size_t i = 0; i < blend_attachments.size(); ++i)
    {
        vk::PipelineColorBlendAttachmentState& blend = blend_attachments[i];
        uint8_t const mask = i < create_info.color_write_masks.size() ? create_info.color_write_masks[i] : ColorWriteMask::All;
        blend.colorWriteMask = vk::ColorComponentFlags(mask & ColorWriteMask::All);
        blend.colorBlendOp = vk::BlendOp::eAdd;
        blend.alphaBlendOp = vk::BlendOp::eAdd;

        switch (blend_preset)
        {
        case BlendPreset::Opaque:
            break;
        case BlendPreset::Alpha:
            // colour = src * src_alpha + dst * (1 - src_alpha); alpha = src_alpha * 1 + dst_alpha * 0 (ONE / ZERO).
            // Matches the D3D11 AlphaBlend state: the destination alpha is overwritten, not blended.
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
            blend.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
            blend.dstAlphaBlendFactor = vk::BlendFactor::eZero;
            break;
        case BlendPreset::Additive:
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
            blend.dstColorBlendFactor = vk::BlendFactor::eOne;
            blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
            blend.dstAlphaBlendFactor = vk::BlendFactor::eOne;
            break;
        case BlendPreset::Premultiplied:
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = vk::BlendFactor::eOne;
            blend.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
            blend.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
            break;
        }
    }
    vk::PipelineColorBlendStateCreateInfo color_blend_state_ci{
        .attachmentCount = static_cast<uint32_t>(blend_attachments.size()),
        .pAttachments = blend_attachments.data()
    };
    vk::CullModeFlags cull_mode = vk::CullModeFlagBits::eNone;
    if (create_info.do_face_culling)
    {
        if (create_info.cull_mode == CullMode::Back)
            cull_mode = vk::CullModeFlagBits::eBack;
        else if (create_info.cull_mode == CullMode::Front)
            cull_mode = vk::CullModeFlagBits::eFront;
    }
    vk::PipelineRasterizationStateCreateInfo rasterization_state_ci{
        .cullMode = cull_mode,
        .frontFace = create_info.front_face == FrontFace::Clockwise ? vk::FrontFace::eClockwise : vk::FrontFace::eCounterClockwise,
        .depthBiasEnable = create_info.depth_bias_enable ? VK_TRUE : VK_FALSE,
        .depthBiasConstantFactor = create_info.depth_bias_constant,
        .depthBiasClamp = create_info.depth_bias_clamp,
        .depthBiasSlopeFactor = create_info.depth_bias_slope,
        .lineWidth = 1.0f,
    };
    vk::PipelineMultisampleStateCreateInfo multisample_state_ci{
        .rasterizationSamples = static_cast<vk::SampleCountFlagBits>(std::max(create_info.sample_count, 1u))
    };

    vk::GraphicsPipelineCreateInfo pipeline_ci{
        .pNext = &rendering_ci,
        .stageCount = static_cast<uint32_t>(shader_stages.size()),
        .pStages = shader_stages.data(),
        .pVertexInputState = &vertex_input_state_ci,
        .pInputAssemblyState = &input_assembly_state_ci,
        .pViewportState = &viewport_state_ci,
        .pRasterizationState = &rasterization_state_ci,
        .pMultisampleState = &multisample_state_ci,
        .pDepthStencilState = &depth_stencil_state_ci,
        .pColorBlendState = &color_blend_state_ci,
        .pDynamicState = &dynamic_state_ci,
        .layout = m_pipeline_layout
    };

    const double setup_ms = setup_timer.elapsed_ms();

    Stopwatch pipeline_timer;
    vk::Pipeline pipeline;
    pipeline = chk(device.createGraphicsPipeline(nullptr, pipeline_ci));
    const double pipeline_ms = pipeline_timer.elapsed_ms();

    Log::info(LogCategory::RHI, "Graphics pipeline \"{}\" built in {:.2f} ms (shader modules {:.2f}, setup {:.2f}, vkCreateGraphicsPipelines {:.2f})",
        create_info.debug_name.empty() ? "unspecified" : create_info.debug_name,
        total_timer.elapsed_ms(), module_ms, setup_ms, pipeline_ms);

    // The pipeline holds its own copy of the shader code, so the modules can go right away.
    device.destroyShaderModule(ps_module);
    device.destroyShaderModule(vs_module);

    return pipeline;
}

vk::Pipeline VulkanComputePipelineRHI::build_pipeline(PipelineDesc const& create_info)
{
    auto device = VulkanRHI::get()->get_device();

    Stopwatch total_timer;

    // The SPIR-V was compiled when the shader was registered with the ShaderCache.
    std::span<const uint32_t> spirv = ShaderCache::get().get_spirv(create_info.cs_shader);
    if (spirv.empty())
    {
        Log::error(LogCategory::RHI, "No SPIR-V for shader {} (not registered, or it failed to compile)", ShaderCache::get().describe(create_info.cs_shader));
        return nullptr;
    }

    Stopwatch step_timer;
    vk::ShaderModuleCreateInfo shader_module_ci{
        .codeSize = spirv.size_bytes(),
        .pCode = spirv.data()
    };

    vk::ShaderModule shader_module = chk(device.createShaderModule(shader_module_ci));
    const double module_ms = step_timer.elapsed_ms();
    Log::info(LogCategory::RHI, "Shader loaded ({}, {} bytes SPIR-V)", ShaderCache::get().describe(create_info.cs_shader), spirv.size_bytes());

    // Covers filling in the pipeline state (the layouts already exist).
    step_timer.reset();

    vk::PipelineShaderStageCreateInfo shader_stage_ci{
        .pNext = nullptr,
        .flags = vk::PipelineShaderStageCreateFlags(),
        .stage = vk::ShaderStageFlagBits::eCompute,
        .module = shader_module,
        .pName = "main",
        .pSpecializationInfo = nullptr
    };

    vk::PipelineCreateFlags2CreateInfo flags;
    if (create_info.use_resource_heap)
    {
        flags.flags |= vk::PipelineCreateFlagBits2::eDescriptorHeapEXT;
    }

    vk::ComputePipelineCreateInfo pipeline_ci{
        // Only chained for heap pipelines, so other pipelines keep their pre-heap create info.
        .pNext = create_info.use_resource_heap ? &flags : nullptr,
        .flags = vk::PipelineCreateFlags(),
        .stage = shader_stage_ci,
        .layout = m_pipeline_layout
    };

    const double setup_ms = step_timer.elapsed_ms();

    step_timer.reset();
    vk::Pipeline pipeline;
    pipeline = chk(device.createComputePipeline(nullptr, pipeline_ci));
    const double pipeline_ms = step_timer.elapsed_ms();

    Log::info(LogCategory::RHI, "Compute pipeline \"{}\" built in {:.2f} ms (shader module {:.2f}, setup {:.2f}, vkCreateComputePipelines {:.2f})",
        create_info.debug_name.empty() ? "unspecified" : create_info.debug_name,
        total_timer.elapsed_ms(), module_ms, setup_ms, pipeline_ms);

    // The pipeline holds its own copy of the shader code, so the module can go right away.
    device.destroyShaderModule(shader_module);

    return pipeline;
}

void VulkanBindGroupRHI::create(BindGroupCreateInfo const& create_info)
{
    // #TODO: Implement descriptor pool allocator
    auto descriptor_pool = VulkanRHI::get()->get_global_descriptor_pool();
    auto device = VulkanRHI::get()->get_device();

    std::array<vk::DescriptorSetLayout, 1> layouts = {
        static_cast<VulkanPipelineRHI*>(create_info.pipeline)->get_descriptor_set_layout(),
    };

    // At the moment we only support 1 descriptor set in a bind group but this seems very restrictive
    vk::DescriptorSetVariableDescriptorCountAllocateInfo variable_desc_count_ai;
    bool has_variable = create_info.bindings.back().is_variable;
    if (has_variable)
    {
        variable_desc_count_ai = {
            .descriptorSetCount = 1,
            .pDescriptorCounts = &create_info.bindings.back().count
        };
    }

    std::vector<vk::WriteDescriptorSet> writes;
    std::vector<vk::DescriptorImageInfo> image_infos;

    // Hack to ensure this is always big enough and doesn't realloc
    image_infos.reserve(create_info.bindings.size());

    {
        vk::DescriptorSetAllocateInfo alloc_info{
            .pNext = nullptr,
            .descriptorPool = descriptor_pool,
            .descriptorSetCount = 1,
            .pSetLayouts = layouts.data()
        };

        vk::StructureChain<vk::DescriptorSetAllocateInfo, vk::DescriptorSetVariableDescriptorCountAllocateInfo> alloc_info_chain{
            alloc_info,
            variable_desc_count_ai
        };
        chk(device.allocateDescriptorSets(&alloc_info_chain.get<vk::DescriptorSetAllocateInfo>(), &m_set));

        for (uint32_t binding_index = 0; binding_index < create_info.bindings.size(); ++binding_index)
        {
            auto const& binding = create_info.bindings[binding_index];
            if (binding.is_variable)
                continue;

            vk::DescriptorBufferInfo const& buffer_info = cast_to<VulkanBufferRHI>(binding.buffer)->get_descriptor_info();

            uint32_t offset = image_infos.size();
            append_image_infos(binding, image_infos);

            writes.push_back(vk::WriteDescriptorSet{
                .dstSet = m_set,
                .dstBinding = binding_index,
                .descriptorCount = 1,
                .descriptorType = rhi_flag_convert<vk::DescriptorType>(binding.type),
                .pImageInfo = image_infos.data() + offset,
                .pBufferInfo = &buffer_info,
            });
        }
    }
    device.updateDescriptorSets(writes, {});
}

void VulkanBindGroupRHI::destroy()
{
    // Assuming we are in the global pool we can free descriptor sets...
    // #TODO: if we implement a more complex descriptor pool allocator this will need to be reworked
    auto device = VulkanRHI::get()->get_device();
    auto pool = VulkanRHI::get()->get_global_descriptor_pool();
    chk(device.freeDescriptorSets(pool, m_set));
}

PipelineHandle VulkanRHI::create_compute(PipelineDesc const& desc)
{
    return create_resource<VulkanComputePipelineRHI>(desc);
}

PipelineHandle VulkanRHI::create_graphics(PipelineDesc const& desc)
{
    return create_resource<VulkanGraphicsPipelineRHI>(desc);
}

} // namespace gfx
