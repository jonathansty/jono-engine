#pragma once

#include "Core.h"
#include <filesystem>

namespace IO
{

// File mode to indicate if a file can be read/written to.
enum class Mode
{
    Read,
    Write,
};

enum class SeekMode
{
    FromBeginning,
    FromCurrent,
    FromEnd,
};

// IFile
//
// Interface to define operations that can be executed
// on a file. Each platform it's IO implementation will return a pointer to a derived IFile object.
struct IFile
{
    virtual ~IFile() = default;

    virtual bool is_binary() const = 0;

    virtual Mode get_mode() const = 0;

    virtual u32 write(void const* src, u32 size) = 0;

    virtual u32 read(void* dst, u32 size) = 0;

    virtual void seek(s64 offset, SeekMode mode) = 0;

    virtual u64 tell() const = 0;

    virtual void* get_raw_handle() const = 0;

    u64 get_size()
    {
        u64 curr = tell();

        seek(0, SeekMode::FromEnd);
        u64 end = tell();

        seek(curr, SeekMode::FromBeginning);
        return end;
    }
};
using IFileRef = std::shared_ptr<IFile>;

// IPlatformIO
//
// Interface defining the available operations to interact with the file system.
class CORE_API IPlatformIO
{
public:
    virtual ~IPlatformIO() = default;

    virtual std::string resolve_path(std::string const& path) = 0;

    virtual bool create_directory(char const* path) = 0;

    virtual bool exists(char const* path) = 0;

    virtual void mount(char const* path) = 0;

    virtual std::string const& get_mount_root() const = 0;

    virtual std::string to_resource_path(std::filesystem::path const& path) const = 0;

    virtual bool reveal_in_file_manager(std::filesystem::path const& path) = 0;

    virtual bool open_with_default_app(std::filesystem::path const& path) = 0;

    virtual std::string open_file_dialog(char const* filter = "All Files (*.*)\0*.*\0", char const* initial_dir = nullptr) = 0;

    virtual std::string save_file_dialog(char const* filter = "All Files (*.*)\0*.*\0", char const* default_ext = nullptr, char const* initial_dir = nullptr) = 0;

    virtual IFileRef open_file(char const* path, Mode mode, bool binary = false) = 0;

    virtual void close_file(IFileRef const& file) = 0;
};
using IPlatformIORef = std::shared_ptr<IPlatformIO>;

CORE_API IPlatformIORef create();

CORE_API void set(IPlatformIORef io);

CORE_API IPlatformIORef const& get();

} // namespace IO