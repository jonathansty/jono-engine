#pragma once

// base vertex structure
namespace gfx
{

// Opaque handle to the platform window (an SDL_Window* when using SDL2). Keeps SDL out of the RHI headers.
struct NativeWindow
{
    void* sdl_window = nullptr;
};

// Refers to a shader registered with the ShaderCache (shader_cache.h). An index into the cache's
// entry list, so it stays valid across reloads.
struct ShaderHandle
{
    static constexpr uint32_t invalid_index = ~0u;

    uint32_t index = invalid_index;

    [[nodiscard]] bool is_valid() const { return index != invalid_index; }
    bool operator==(ShaderHandle const&) const = default;
};

struct Vertex 
{
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
	glm::vec4 color;
    glm::vec4 tangent;
};

struct Viewport
{
	float x = {};
	float y = {};
	float width = {};
	float height = {};
	float minDepth = {};
	float maxDepth = {};
};
struct Rect2D
{
	int32_t x = 0, y = 0;
	uint32_t width = 0, height = 0;
};

struct Extent3D
{
	uint32_t width;
	uint32_t height;
	uint32_t depth;
};

struct Offset3D
{
	int32_t x;
	int32_t y;
	int32_t z;
};

struct ImageSubresourceLayers
{
	ImageAspectFlags    aspect_mask;

	uint32_t              mip_level;
	uint32_t              base_array_layer;
	uint32_t              layer_count;
};

struct BufferImageCopy
{
	uint64_t buffer_offset;
	uint32_t buffer_row_length;
	uint32_t buffer_image_height;

	// #TODO
	ImageSubresourceLayers    image_subresource;

	Offset3D                  image_offset;
	Extent3D                  image_extent;
};


// #TODO: experimental
template<typename ObjType>
struct Handle final
{
    Handle() = default;
	Handle(uint32_t index, uint32_t gen)
		: index(index), gen(gen)
	{
	}


    uint32_t index = 0;
    uint32_t gen = 0;

};

// #TODO: experimental
template<typename ObjType, typename ImplObjType>
class Pool final
{
public:
	struct PoolEntry
	{
		PoolEntry(ImplObjType& obj) : data(std::move(obj)) {}

		ImplObjType data = {};
		uint32_t gen = 1;
		uint32_t next_free = kListEndSentinel;
	};

	Handle<ObjType> create(ImplObjType&& data)
	{
		uint32_t idx = 0;
		if (free_list_head != kListEndSentinel)
		{
			idx = free_list_head;
			free_list_head = m_objects[idx].next_free;
			m_objects[idx].data = std::move(data);
		}
		else
		{
			idx = (uint32_t)m_objects.size();
			m_objects.emplace_back(data);
		}
		num_objects++;
		return Handle<ObjType>{ idx, m_objects[idx].gen };
	}

	ImplObjType* get(Handle<ObjType> handle)
	{
		if (handle.index >= m_objects.size())
		{
			return nullptr;
		}
		PoolEntry& entry = m_objects[handle.index];
		if (entry.gen != handle.gen)
		{
			return nullptr;
		}
		return &entry.data;
	}

	void destroy(Handle<ObjType> handle)
	{
		const uint32_t index = handle.index;
		m_objects[index].gen++;
		m_objects[index].data = {};
		m_objects[index].next_free = free_list_head;
		free_list_head = index;
		--num_objects;
	}

private:
	static constexpr uint32_t kListEndSentinel = 0xffffffff;

  
	uint32_t free_list_head = kListEndSentinel;
    uint32_t num_objects = 0;
    std::vector<PoolEntry> m_objects;

};

}