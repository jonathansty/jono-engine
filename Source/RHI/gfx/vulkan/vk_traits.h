#pragma once
/* 
* Helper file that defines traits used for vulkan objects. 
* Includes traits for: 
* - Debug names (e.g. object type)
*/

template<typename T>
struct VulkanRHIObjectTraits {
    static_assert(false, "Unsupported Vulkan RHI object type! If this triggers we are instantiating the traits for a type that does not have a specialization. Please provide a specialization for this type to be able to use it with debug names.");
};

#define IMPLEMENT_OBJECT_TYPE_TRAIT(type, in_object_type) \
    template<> \
    struct VulkanRHIObjectTraits<type> \
    { \
        static constexpr vk::ObjectType object_type = vk::ObjectType::in_object_type; \
    }; 

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::Buffer, eBuffer);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkBuffer, eBuffer);

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::Image, eImage);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkImage, eImage);

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::Sampler, eSampler);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkSampler, eSampler);

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::Semaphore, eSemaphore);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkSemaphore, eSemaphore);

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::Fence, eFence);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkFence, eFence);

IMPLEMENT_OBJECT_TYPE_TRAIT(vk::CommandBuffer, eCommandBuffer);
IMPLEMENT_OBJECT_TYPE_TRAIT(VkCommandBuffer, eCommandBuffer);
