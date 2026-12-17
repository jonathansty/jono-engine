#pragma once

#include <memory>

namespace gfx
{

// Creates a backend resource object and calls its create() with the given arguments.
template<typename T, typename ... Args>
inline std::shared_ptr<T> create_resource(Args ... args)
{
    auto result = std::make_shared<T>();
    result->create(args ... );
    return result;
}

} // namespace gfx
