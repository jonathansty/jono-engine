#include "core.pch.h"
#include "PlatformIO.h"

#ifdef WIN64
#include <commdlg.h>
#include <shellapi.h>
#endif

namespace IO
{

#ifdef WIN64

class Win64File final : public IFile
{
public:
    Win64File(char const* path, FILE* s, Mode m, bool binary)
      : m_path(path)
      , m_mode(m)
      , m_stream(s)
      , m_binary(binary)
    {
    }

    ~Win64File() override
    {
        // When a file goes out of scope force a close
        if (m_stream)
        {
            fclose(m_stream);
            m_stream = nullptr;
        }
    }

    bool is_binary() const override { return m_binary; }

    Mode get_mode() const override { return m_mode; }

    u32 write(void const* src, u32 size) override
    {
        return static_cast<u32>(fwrite(src, sizeof(u8), size, m_stream));
    }

    u32 read(void* dst, u32 size) override
    {
        return static_cast<u32>(fread(dst, sizeof(u8), size, m_stream));
    }

    void seek(s64 offset, SeekMode mode) override
    {
        int m = SEEK_CUR;
        if (mode == SeekMode::FromBeginning)
        {
            m = SEEK_SET;
        }
        if (mode == SeekMode::FromEnd)
        {
            m = SEEK_END;
        }
        fseek(m_stream, long(offset), m);
    }

    u64 tell() const override { return ftell(m_stream); }

    void* get_raw_handle() const override { return m_stream; }

    std::string m_path;
    Mode m_mode = Mode::Read;
    FILE* m_stream = nullptr;
    bool m_binary = false;
};

class Win64IO final : public IPlatformIO
{
public:
    Win64IO()
      : m_root(".")
    {
    }

    bool create_directory(char const* path) override
    {
        std::error_code ec;
        std::filesystem::path p{ path };

        auto parent = p.parent_path();
        return std::filesystem::create_directories(parent, ec);
    }

    bool exists(char const* path) override
    {
        std::string tmp = resolve_path(path);
        return std::filesystem::exists(tmp);
    }

    void mount(char const* path) override
    {
        m_root = path;
    }

    std::string const& get_mount_root() const override
    {
        return m_root;
    }

    std::string to_resource_path(std::filesystem::path const& path) const override
    {
        auto to_generic_utf8 = [](std::filesystem::path const& p) -> std::string
        {
            std::u8string const u8 = p.generic_u8string();
            return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
        };

        std::error_code ec;
        std::filesystem::path abs_root = std::filesystem::weakly_canonical(std::filesystem::path(m_root), ec);
        std::filesystem::path abs_path = std::filesystem::weakly_canonical(path, ec);
        if (!ec)
        {
            std::filesystem::path rel = std::filesystem::relative(abs_path, abs_root, ec);
            if (!ec)
            {
                std::string rel_str = to_generic_utf8(rel);
                if (rel_str == "." || rel_str.empty())
                {
                    return "res:/";
                }
                if (!rel_str.starts_with(".."))
                {
                    return fmt::format("res:/{}", rel_str);
                }
            }
        }
        return to_generic_utf8(path);
    }

    bool reveal_in_file_manager(std::filesystem::path const& path) override
    {
        std::error_code ec;
        std::filesystem::path abs_path = std::filesystem::weakly_canonical(path, ec);
        if (ec)
        {
            abs_path = path;
        }

        if (std::filesystem::is_directory(abs_path, ec))
        {
            HINSTANCE result = ShellExecuteW(nullptr, L"open", abs_path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return reinterpret_cast<intptr_t>(result) > 32;
        }

        std::wstring args = L"/select,\"" + abs_path.wstring() + L"\"";
        HINSTANCE result = ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<intptr_t>(result) > 32;
    }

    bool open_with_default_app(std::filesystem::path const& path) override
    {
        std::error_code ec;
        std::filesystem::path abs_path = std::filesystem::weakly_canonical(path, ec);
        if (ec)
        {
            abs_path = path;
        }

        HINSTANCE result = ShellExecuteW(nullptr, L"open", abs_path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<intptr_t>(result) > 32;
    }

    std::string open_file_dialog(char const* filter, char const* initial_dir) override
    {
        OPENFILENAMEA ofn{};
        char file_buf[4096]{};

        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = filter ? filter : "All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = sizeof(file_buf);
        ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

        std::string init_dir_str;
        if (initial_dir && initial_dir[0] != '\0')
        {
            init_dir_str = resolve_path(initial_dir);
            ofn.lpstrInitialDir = init_dir_str.c_str();
        }

        if (GetOpenFileNameA(&ofn))
        {
            return std::string(file_buf);
        }
        return {};
    }

    std::string save_file_dialog(char const* filter, char const* default_ext, char const* initial_dir) override
    {
        OPENFILENAMEA ofn{};
        char file_buf[4096]{};

        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = filter ? filter : "All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = sizeof(file_buf);
        ofn.lpstrDefExt = default_ext;
        ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

        std::string init_dir_str;
        if (initial_dir && initial_dir[0] != '\0')
        {
            init_dir_str = resolve_path(initial_dir);
            ofn.lpstrInitialDir = init_dir_str.c_str();
        }

        if (GetSaveFileNameA(&ofn))
        {
            return std::string(file_buf);
        }
        return {};
    }

    std::string resolve_path(std::string const& path) override
    {
        // Check if path is relative
        std::filesystem::path p{ path };

        // Absolute paths just get resolved straight
        if (p.is_absolute())
        {
            return path;
        }

        // Relative paths need to be resolved to the root
        if (path.starts_with("res:"))
        {
            return fmt::format("{}/{}", m_root, path.substr(sizeof("res:")));
        }
        return path;
    }

    std::shared_ptr<IFile> open_file(char const* path, Mode mode, bool binary) override
    {
        if (!exists(path) && mode == Mode::Write)
        {
            create_directory(path);
        }

        if (exists(path) || mode == Mode::Write)
        {
            std::string t = "";
            switch (mode)
            {
                case Mode::Read:
                    t = "r";
                    break;
                case Mode::Write:
                    t = "w";
                    break;
                default:
                    break;
            }

            if (binary)
            {
                t += "b";
            }

            std::string tmp = resolve_path(path);
            FILE* s = nullptr;
            auto err = fopen_s(&s, tmp.c_str(), t.c_str());
            if (s == nullptr)
            {
                char buffer[256];
                strerror_s(buffer, err);
                fmt::print("Failed to open file. Error: {}", buffer);
                return nullptr;
            }
            return std::make_shared<Win64File>(tmp.c_str(), s, mode, binary);
        }

        return nullptr;
    }

    void close_file(IFileRef const& file) override
    {
        Win64File* win_file = static_cast<Win64File*>(file.get());
        if (win_file->m_stream)
        {
            fclose(win_file->m_stream);
        }

        // Clear out the stream on the file
        win_file->m_stream = nullptr;
    }

private:
    std::string m_root;
};

#endif

IPlatformIORef create()
{
#if defined(WIN64)
    return std::make_shared<Win64IO>();
#else
    throw std::exception("Platform not supported!");
    return nullptr;
#endif
}

static IPlatformIORef s_io;
void set(IPlatformIORef io)
{
    s_io = io;
}

IPlatformIORef const& get()
{
    // Create IO if it doesn't exist yet!
    if (!s_io)
    {
        s_io = create();
    }
    return s_io;
}

} // namespace IO