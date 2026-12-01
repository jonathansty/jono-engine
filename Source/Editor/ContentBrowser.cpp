#include "editor.pch.h"
#include "ContentBrowser.h"

#include "ContentFileOps.h"
#include "core/Logging.h"
#include "core/PlatformIO.h"

#include <algorithm>
#include <cstring>
#include <ctime>

namespace
{

constexpr char const* c_modal_new_folder = "New Folder##CBModal";
constexpr char const* c_modal_rename = "Rename##CBModal";
constexpr char const* c_modal_delete = "Confirm Delete##CBModal";
constexpr char const* c_internal_drag_drop_type = "CONTENT_BROWSER_INTERNAL_MOVE";
constexpr std::chrono::milliseconds c_watch_debounce_ms{ 250 };

std::string path_to_utf8(std::filesystem::path const& path)
{
    std::u8string const u8 = path.u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

void copy_to_buffer(char* dst, std::size_t dst_size, std::string_view src)
{
    if (dst_size == 0)
    {
        return;
    }
    std::size_t const len = std::min(src.size(), dst_size - 1);
    if (len > 0)
    {
        std::memcpy(dst, src.data(), len);
    }
    dst[len] = '\0';
}

std::string format_file_size(u64 bytes)
{
    if (bytes < 1024)
    {
        return fmt::format("{} B", bytes);
    }
    f64 kb = static_cast<f64>(bytes) / 1024.0;
    if (kb < 1024.0)
    {
        return fmt::format("{:.1f} KB", kb);
    }
    f64 mb = kb / 1024.0;
    if (mb < 1024.0)
    {
        return fmt::format("{:.2f} MB", mb);
    }
    f64 gb = mb / 1024.0;
    return fmt::format("{:.2f} GB", gb);
}

std::string format_timestamp(s64 unix_seconds)
{
    if (unix_seconds <= 0)
    {
        return "-";
    }

    std::time_t const tt = static_cast<std::time_t>(unix_seconds);
    std::tm tm_buf{};
#ifdef _WIN32
    if (localtime_s(&tm_buf, &tt) != 0)
    {
        return "-";
    }
#else
    if (localtime_r(&tt, &tm_buf) == nullptr)
    {
        return "-";
    }
#endif

    char buf[32]{};
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm_buf) == 0)
    {
        return "-";
    }
    return std::string(buf);
}

ImU32 asset_type_badge_color(AssetType type)
{
    switch (type)
    {
        case AssetType::Folder:
            return IM_COL32(214, 168, 72, 255);
        case AssetType::Model:
            return IM_COL32(94, 156, 224, 255);
        case AssetType::Texture:
            return IM_COL32(114, 191, 128, 255);
        case AssetType::Material:
            return IM_COL32(186, 118, 212, 255);
        case AssetType::Scene:
            return IM_COL32(224, 120, 96, 255);
        case AssetType::Config:
            return IM_COL32(146, 162, 178, 255);
        case AssetType::Font:
            return IM_COL32(204, 152, 112, 255);
        case AssetType::Shader:
            return IM_COL32(96, 196, 204, 255);
        case AssetType::Unknown:
        default:
            return IM_COL32(128, 128, 136, 255);
    }
}

bool is_ancestor_of(std::string const& ancestor_rel, std::string const& target_rel)
{
    if (ancestor_rel.empty())
    {
        return !target_rel.empty();
    }
    if (target_rel.size() <= ancestor_rel.size())
    {
        return false;
    }
    return target_rel.starts_with(ancestor_rel) && target_rel[ancestor_rel.size()] == '/';
}

std::string get_parent_relative_path(std::string const& relative_path)
{
    std::size_t const pos = relative_path.find_last_of('/');
    if (pos == std::string::npos)
    {
        return {};
    }
    return relative_path.substr(0, pos);
}

} // namespace

ContentBrowser::~ContentBrowser()
{
    stop_filesystem_watcher();
    m_thumbnails.clear();
}

void ContentBrowser::init(std::filesystem::path const& root_path)
{
    stop_filesystem_watcher();
    m_thumbnails.clear();

    m_index.rebuild(root_path);
    if (!m_initialized)
    {
        register_default_content_handlers(m_handlers);
    }
    m_initialized = true;
    m_current_dir.clear();
    m_history.clear();
    m_history.push_back(m_current_dir);
    m_history_index = 0;
    m_selected_paths.clear();
    m_last_clicked_path.clear();
    m_status_error.clear();
    m_visible_dirty = true;

    start_filesystem_watcher();
}

void ContentBrowser::refresh()
{
    if (!m_initialized)
    {
        if (IO::IPlatformIORef const& io = IO::get(); io)
        {
            init(io->get_mount_root());
        }
        return;
    }

    m_index.rebuild(m_index.get_root_path());

    while (!m_current_dir.empty() && !m_index.find_directory(m_current_dir))
    {
        m_current_dir = get_parent_relative_path(m_current_dir);
    }

    m_visible_dirty = true;
}

void ContentBrowser::start_filesystem_watcher()
{
#ifdef WIN64
    stop_filesystem_watcher();

    std::filesystem::path const& root = m_index.get_root_path();
    std::error_code ec;
    if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec))
    {
        return;
    }

    DWORD const filter =
        FILE_NOTIFY_CHANGE_FILE_NAME |
        FILE_NOTIFY_CHANGE_DIR_NAME |
        FILE_NOTIFY_CHANGE_LAST_WRITE |
        FILE_NOTIFY_CHANGE_SIZE;

    HANDLE handle = FindFirstChangeNotificationW(root.wstring().c_str(), TRUE, filter);
    if (handle != INVALID_HANDLE_VALUE)
    {
        m_watch_handle = handle;
    }
#endif
}

void ContentBrowser::stop_filesystem_watcher()
{
#ifdef WIN64
    if (m_watch_handle != nullptr)
    {
        FindCloseChangeNotification(static_cast<HANDLE>(m_watch_handle));
        m_watch_handle = nullptr;
    }
#endif
    m_watch_dirty = false;
}

void ContentBrowser::poll_filesystem_watcher()
{
#ifdef WIN64
    if (m_watch_handle != nullptr)
    {
        HANDLE handle = static_cast<HANDLE>(m_watch_handle);
        while (WaitForSingleObject(handle, 0) == WAIT_OBJECT_0)
        {
            m_watch_dirty = true;
            m_watch_dirty_since = std::chrono::steady_clock::now();
            if (!FindNextChangeNotification(handle))
            {
                stop_filesystem_watcher();
                break;
            }
        }
    }
#endif

    if (m_watch_dirty)
    {
        auto const elapsed = std::chrono::steady_clock::now() - m_watch_dirty_since;
        if (elapsed >= c_watch_debounce_ms)
        {
            m_watch_dirty = false;
            refresh();
        }
    }
}

void ContentBrowser::navigate_to(std::string const& relative_dir, bool record_history)
{
    if (!m_index.find_directory(relative_dir))
    {
        return;
    }

    if (m_current_dir == relative_dir)
    {
        return;
    }

    m_current_dir = relative_dir;
    m_pending_reveal_dir = relative_dir;
    m_status_error.clear();
    clear_selection();
    m_visible_dirty = true;

    if (record_history)
    {
        if (m_history_index >= 0 && static_cast<std::size_t>(m_history_index + 1) < m_history.size())
        {
            m_history.resize(static_cast<std::size_t>(m_history_index + 1));
        }
        m_history.push_back(m_current_dir);
        m_history_index = static_cast<s32>(m_history.size()) - 1;
    }
}

bool ContentBrowser::can_navigate_back() const
{
    return m_history_index > 0;
}

bool ContentBrowser::can_navigate_forward() const
{
    return m_history_index >= 0 && static_cast<std::size_t>(m_history_index + 1) < m_history.size();
}

bool ContentBrowser::can_navigate_up() const
{
    return !m_current_dir.empty();
}

void ContentBrowser::navigate_back()
{
    while (can_navigate_back())
    {
        --m_history_index;
        std::string const& target = m_history[static_cast<std::size_t>(m_history_index)];
        if (m_index.find_directory(target))
        {
            navigate_to(target, false);
            return;
        }
    }
}

void ContentBrowser::navigate_forward()
{
    while (can_navigate_forward())
    {
        ++m_history_index;
        std::string const& target = m_history[static_cast<std::size_t>(m_history_index)];
        if (m_index.find_directory(target))
        {
            navigate_to(target, false);
            return;
        }
    }
}

void ContentBrowser::navigate_up()
{
    if (!can_navigate_up())
    {
        return;
    }
    navigate_to(get_parent_relative_path(m_current_dir), true);
}

void ContentBrowser::clear_selection()
{
    m_selected_paths.clear();
    m_last_clicked_path.clear();
}

bool ContentBrowser::is_selected(std::string const& relative_path) const
{
    return m_selected_paths.find(relative_path) != m_selected_paths.end();
}

ContentEntry const* ContentBrowser::find_entry_by_relative_path(std::string const& relative_path) const
{
    if (ContentDirectoryNode const* dir = m_index.find_directory(relative_path); dir)
    {
        return &dir->info;
    }

    std::string const parent_rel = get_parent_relative_path(relative_path);
    ContentDirectoryNode const* parent = m_index.find_directory(parent_rel);
    if (!parent)
    {
        return nullptr;
    }

    for (ContentEntry const& file : parent->files)
    {
        if (file.relative_path == relative_path)
        {
            return &file;
        }
    }
    return nullptr;
}

std::vector<ContentEntry const*> ContentBrowser::gather_selected_entries(ContentEntry const& primary_entry) const
{
    std::vector<ContentEntry const*> result;
    if (m_selected_paths.size() <= 1 || !is_selected(primary_entry.relative_path))
    {
        result.push_back(&primary_entry);
        return result;
    }

    for (ContentEntry const& entry : m_visible_entries)
    {
        if (is_selected(entry.relative_path))
        {
            result.push_back(&entry);
        }
    }

    if (result.empty())
    {
        result.push_back(&primary_entry);
    }
    return result;
}

void ContentBrowser::handle_item_selection(ContentEntry const& entry, std::size_t visible_index)
{
    ImGuiIO const& io = ImGui::GetIO();

    if (io.KeyShift && !m_last_clicked_path.empty())
    {
        std::size_t anchor_index = visible_index;
        for (std::size_t i = 0; i < m_visible_entries.size(); ++i)
        {
            if (m_visible_entries[i].relative_path == m_last_clicked_path)
            {
                anchor_index = i;
                break;
            }
        }

        if (!io.KeyCtrl)
        {
            m_selected_paths.clear();
        }

        std::size_t const start = std::min(anchor_index, visible_index);
        std::size_t const end = std::max(anchor_index, visible_index);
        for (std::size_t i = start; i <= end; ++i)
        {
            m_selected_paths.insert(m_visible_entries[i].relative_path);
        }
        return;
    }

    if (io.KeyCtrl)
    {
        if (is_selected(entry.relative_path))
        {
            m_selected_paths.erase(entry.relative_path);
        }
        else
        {
            m_selected_paths.insert(entry.relative_path);
        }
        m_last_clicked_path = entry.relative_path;
        return;
    }

    m_selected_paths.clear();
    m_selected_paths.insert(entry.relative_path);
    m_last_clicked_path = entry.relative_path;
}

void ContentBrowser::open_entry(ContentEntry const& entry)
{
    if (entry.is_directory)
    {
        navigate_to(entry.relative_path, true);
        return;
    }

    ContentActionContext ctx{
        entry,
        gather_selected_entries(entry),
        *this
    };

    if (m_handlers.dispatch_open(ctx))
    {
        return;
    }

    if (m_on_open_asset)
    {
        m_on_open_asset(entry.resource_path, entry.asset_type);
        return;
    }

    if (IO::IPlatformIORef const& io = IO::get(); io)
    {
        io->open_with_default_app(entry.absolute_path);
    }
}

bool ContentBrowser::open_resource_path(std::string const& resource_path)
{
    std::string rel = resource_path;
    if (rel.starts_with("res:/"))
    {
        rel.erase(0, 5);
    }
    else if (rel.starts_with("res:"))
    {
        rel.erase(0, 4);
    }

    ContentEntry const* entry = find_entry_by_relative_path(rel);
    if (!entry)
    {
        return false;
    }

    open_entry(*entry);
    return true;
}

void ContentBrowser::rebuild_visible_entries_if_dirty()
{
    if (!m_visible_dirty && m_cached_index_version == m_index.get_version())
    {
        return;
    }

    std::vector<ContentEntry const*> queried;
    m_index.query_entries(m_current_dir, m_search_query, queried);

    m_visible_entries.clear();
    m_visible_entries.reserve(queried.size());
    for (ContentEntry const* entry : queried)
    {
        m_visible_entries.push_back(*entry);
    }
    sort_visible_entries();

    m_cached_index_version = m_index.get_version();
    m_visible_dirty = false;
}

void ContentBrowser::sort_visible_entries()
{
    SortColumn const col = m_sort_column;
    bool const asc = m_sort_ascending;

    std::sort(m_visible_entries.begin(), m_visible_entries.end(),
        [col, asc](ContentEntry const& a, ContentEntry const& b)
        {
            if (a.is_directory != b.is_directory)
            {
                return a.is_directory > b.is_directory;
            }

            s32 cmp = 0;
            switch (col)
            {
                case SortColumn::Name:
                    cmp = a.name_lower.compare(b.name_lower);
                    break;
                case SortColumn::Type:
                    cmp = std::strcmp(asset_type_to_string(a.asset_type), asset_type_to_string(b.asset_type));
                    break;
                case SortColumn::Size:
                    cmp = (a.file_size < b.file_size) ? -1 : (a.file_size > b.file_size ? 1 : 0);
                    break;
                case SortColumn::Modified:
                    cmp = (a.last_write_time_seconds < b.last_write_time_seconds) ? -1 : (a.last_write_time_seconds > b.last_write_time_seconds ? 1 : 0);
                    break;
                case SortColumn::Path:
                    cmp = a.parent_relative_path.compare(b.parent_relative_path);
                    break;
            }

            if (cmp == 0)
            {
                cmp = a.name_lower.compare(b.name_lower);
            }

            return asc ? (cmp < 0) : (cmp > 0);
        });
}

void ContentBrowser::render(ImGuiID* dock_id)
{
    if (!m_initialized)
    {
        refresh();
    }

    m_thumbnails.begin_frame();
    poll_filesystem_watcher();

    if (dock_id && (*dock_id != 0))
    {
        ImGui::SetNextWindowDockID(*dock_id, ImGuiCond_Once);
    }

    if (ImGui::Begin("Content Browser", &m_is_open))
    {
        rebuild_visible_entries_if_dirty();
        handle_keyboard_shortcuts();

        render_toolbar();
        ImGui::Separator();

        f32 const status_bar_height = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
        f32 const body_height = std::max(64.0f, ImGui::GetContentRegionAvail().y - status_bar_height);

        s32 const col_count = m_show_details ? 3 : 2;
        ImGuiTableFlags const split_flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoSavedSettings;
        if (ImGui::BeginTable("##ContentBrowserSplit", col_count, split_flags, ImVec2(0.0f, body_height)))
        {
            ImGui::TableSetupColumn("Outliner", ImGuiTableColumnFlags_WidthFixed, 230.0f);
            ImGui::TableSetupColumn("MainView", ImGuiTableColumnFlags_WidthStretch);
            if (m_show_details)
            {
                ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthFixed, 250.0f);
            }

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            render_folder_tree_pane();

            ImGui::TableSetColumnIndex(1);
            render_main_view_pane();

            if (m_show_details)
            {
                ImGui::TableSetColumnIndex(2);
                render_details_pane();
            }

            ImGui::EndTable();
        }

        m_pending_reveal_dir.clear();

        ImGui::Separator();
        render_status_bar();

        render_modals();
    }
    ImGui::End();
}

void ContentBrowser::handle_keyboard_shortcuts()
{
    bool const window_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (!window_focused || ImGui::GetIO().WantTextInput)
    {
        return;
    }

    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
    {
        return;
    }

    ImGuiIO const& io = ImGui::GetIO();

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
    {
        m_focus_search_requested = true;
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false))
    {
        m_selected_paths.clear();
        for (ContentEntry const& entry : m_visible_entries)
        {
            m_selected_paths.insert(entry.relative_path);
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_F5, false))
    {
        refresh();
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
    {
        navigate_up();
    }

    if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false))
    {
        navigate_back();
    }

    if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false))
    {
        navigate_forward();
    }

    if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && m_selected_paths.size() == 1)
    {
        if (ContentEntry const* entry = find_entry_by_relative_path(*m_selected_paths.begin()); entry)
        {
            begin_rename_modal(*entry);
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !m_selected_paths.empty())
    {
        begin_delete_modal_for_selection();
    }
}

void ContentBrowser::render_toolbar()
{
    ImGui::BeginDisabled(!can_navigate_back());
    if (ImGui::Button("<##NavBack"))
    {
        navigate_back();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("Back (Alt+Left)");
    }

    ImGui::SameLine(0.0f, 2.0f);
    ImGui::BeginDisabled(!can_navigate_forward());
    if (ImGui::Button(">##NavForward"))
    {
        navigate_forward();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("Forward (Alt+Right)");
    }

    ImGui::SameLine(0.0f, 2.0f);
    ImGui::BeginDisabled(!can_navigate_up());
    if (ImGui::Button("^##NavUp"))
    {
        navigate_up();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("Up (Backspace)");
    }

    ImGui::SameLine();
    if (ImGui::Button("Refresh"))
    {
        refresh();
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Rescan directory tree (F5)");
    }

    ImGui::SameLine();
    render_breadcrumbs();

    render_search_and_filters();
}

void ContentBrowser::render_breadcrumbs()
{
    ContentDirectoryNode const* root = m_index.get_root();
    std::string const root_label = root ? root->info.name : "Resources";

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));

    if (ImGui::Button(fmt::format("{}##CrumbRoot", root_label).c_str()))
    {
        navigate_to("", true);
    }
    if (root)
    {
        accept_folder_drop_target(root->info);
    }

    if (!m_current_dir.empty())
    {
        std::string accum;
        std::size_t start = 0;
        while (start < m_current_dir.size())
        {
            std::size_t slash = m_current_dir.find('/', start);
            std::string segment = (slash == std::string::npos)
                ? m_current_dir.substr(start)
                : m_current_dir.substr(start, slash - start);

            if (!accum.empty())
            {
                accum += "/";
            }
            accum += segment;

            ImGui::SameLine(0.0f, 2.0f);
            ImGui::TextDisabled("/");
            ImGui::SameLine(0.0f, 2.0f);

            ImGui::PushID(accum.c_str());
            if (ImGui::Button(segment.c_str()))
            {
                navigate_to(accum, true);
            }
            if (ContentDirectoryNode const* crumb_dir = m_index.find_directory(accum); crumb_dir)
            {
                accept_folder_drop_target(crumb_dir->info);
            }
            ImGui::PopID();

            if (slash == std::string::npos)
            {
                break;
            }
            start = slash + 1;
        }
    }

    ImGui::PopStyleVar();
}

void ContentBrowser::render_search_and_filters()
{
    if (m_focus_search_requested)
    {
        ImGui::SetKeyboardFocusHere();
        m_focus_search_requested = false;
    }

    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::InputTextWithHint("##CBSearch", "Search assets... (Ctrl+F)", m_search_buffer, sizeof(m_search_buffer)))
    {
        m_search_query.text = m_search_buffer;
        m_visible_dirty = true;
    }

    if (m_search_buffer[0] != '\0')
    {
        ImGui::SameLine(0.0f, 2.0f);
        if (ImGui::Button("X##ClearSearch"))
        {
            m_search_buffer[0] = '\0';
            m_search_query.text.clear();
            m_visible_dirty = true;
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Clear search");
        }
    }

    ImGui::SameLine();
    if (ImGui::Checkbox("Recursive", &m_search_query.recursive))
    {
        m_visible_dirty = true;
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Search all subfolders under the active directory");
    }

    ImGui::SameLine();
    bool const filter_active = (m_search_query.asset_type_mask != c_all_asset_types_mask);
    if (filter_active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.45f, 0.72f, 1.0f));
    }
    if (ImGui::Button(filter_active ? "Filter *" : "Filter"))
    {
        ImGui::OpenPopup("##CBTypeFilterPopup");
    }
    if (filter_active)
    {
        ImGui::PopStyleColor();
    }

    if (ImGui::BeginPopup("##CBTypeFilterPopup"))
    {
        if (ImGui::Button("All"))
        {
            m_search_query.asset_type_mask = c_all_asset_types_mask;
            m_visible_dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("None"))
        {
            m_search_query.asset_type_mask = 0;
            m_visible_dirty = true;
        }
        ImGui::Separator();

        for (u32 i = 0; i < static_cast<u32>(AssetType::Count); ++i)
        {
            AssetType const type = static_cast<AssetType>(i);
            u32 const bit = asset_type_bit(type);
            bool enabled = (m_search_query.asset_type_mask & bit) != 0;
            if (ImGui::Checkbox(asset_type_to_string(type), &enabled))
            {
                if (enabled)
                {
                    m_search_query.asset_type_mask |= bit;
                }
                else
                {
                    m_search_query.asset_type_mask &= ~bit;
                }
                m_visible_dirty = true;
            }
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    bool const is_grid = (m_view_mode == ViewMode::Grid);
    if (is_grid)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.45f, 0.70f, 1.0f));
    }
    if (ImGui::Button("Grid"))
    {
        m_view_mode = ViewMode::Grid;
    }
    if (is_grid)
    {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine(0.0f, 2.0f);
    if (!is_grid)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.45f, 0.70f, 1.0f));
    }
    if (ImGui::Button("List"))
    {
        m_view_mode = ViewMode::List;
    }
    if (!is_grid)
    {
        ImGui::PopStyleColor();
    }

    if (m_view_mode == ViewMode::Grid)
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        ImGui::SliderFloat("##TileSize", &m_tile_size, 64.0f, 160.0f, "%.0fpx");
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Tile size");
        }
    }

    ImGui::SameLine();
    bool old_show_details = m_show_details;
    if (old_show_details)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.45f, 0.70f, 1.0f));
    }
    if (ImGui::Button("Details"))
    {
        m_show_details = !m_show_details;
    }
    if (old_show_details)
    {
        ImGui::PopStyleColor();
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Toggle asset details & preview drawer");
    }
}

void ContentBrowser::begin_drag_source(ContentEntry const& entry)
{
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        m_dragged_paths_abs.clear();
        m_dragged_paths_rel.clear();

        if (m_selected_paths.size() > 1 && is_selected(entry.relative_path))
        {
            for (ContentEntry const& sel : m_visible_entries)
            {
                if (is_selected(sel.relative_path))
                {
                    m_dragged_paths_abs.push_back(sel.absolute_path);
                    m_dragged_paths_rel.push_back(sel.relative_path);
                }
            }
        }
        else
        {
            m_dragged_paths_abs.push_back(entry.absolute_path);
            m_dragged_paths_rel.push_back(entry.relative_path);
        }

        // External payload for Viewport / Inspector consumers
        ContentAssetDragPayload payload{};
        payload.asset_type = entry.asset_type;
        copy_to_buffer(payload.resource_path, sizeof(payload.resource_path), entry.resource_path);
        ImGui::SetDragDropPayload(c_content_asset_drag_drop_type, &payload, sizeof(payload));

        if (m_dragged_paths_abs.size() > 1)
        {
            ImGui::Text("Moving %zu items", m_dragged_paths_abs.size());
        }
        else
        {
            ImGui::Text("[%s] %s", asset_type_to_badge(entry.asset_type), entry.name.c_str());
        }

        ImGui::EndDragDropSource();
    }
}

void ContentBrowser::accept_folder_drop_target(ContentEntry const& dest_folder)
{
    if (!dest_folder.is_directory)
    {
        return;
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (ImGuiPayload const* payload = ImGui::AcceptDragDropPayload(c_content_asset_drag_drop_type); payload && !m_dragged_paths_abs.empty())
        {
            FileOpResult const res = ContentFileOps::move_entries(m_dragged_paths_abs, dest_folder.absolute_path);
            if (!res.ok)
            {
                m_status_error = res.error;
                LOG_WARNING(Unknown, "ContentBrowser move error: {}", res.error);
            }
            else
            {
                m_status_error.clear();
            }

            for (std::string const& rel : m_dragged_paths_rel)
            {
                m_thumbnails.invalidate(rel);
            }

            m_dragged_paths_abs.clear();
            m_dragged_paths_rel.clear();
            clear_selection();
            refresh();
        }
        ImGui::EndDragDropTarget();
    }
}

void ContentBrowser::render_folder_tree_pane()
{
    if (ImGui::BeginChild("##FolderTreePane", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar))
    {
        if (ContentDirectoryNode const* root = m_index.get_root(); root)
        {
            render_folder_tree_node(*root, true);
        }
    }
    ImGui::EndChild();
}

void ContentBrowser::render_folder_tree_node(ContentDirectoryNode const& node, bool is_root)
{
    ImGui::PushID(node.info.relative_path.empty() ? "__root__" : node.info.relative_path.c_str());

    if (!m_pending_reveal_dir.empty() && is_ancestor_of(node.info.relative_path, m_pending_reveal_dir))
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth;
    if (is_root)
    {
        flags |= ImGuiTreeNodeFlags_DefaultOpen;
    }
    if (node.subdirectories.empty())
    {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (node.info.relative_path == m_current_dir)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    bool const open = ImGui::TreeNodeEx(node.info.name.c_str(), flags);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        navigate_to(node.info.relative_path, true);
    }

    if (!is_root)
    {
        begin_drag_source(node.info);
    }
    accept_folder_drop_target(node.info);

    if (ImGui::BeginPopupContextItem("##FolderTreeCtx"))
    {
        render_folder_context_menu(node.info, is_root);
        ImGui::EndPopup();
    }

    if (open)
    {
        for (auto const& child : node.subdirectories)
        {
            render_folder_tree_node(*child, false);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void ContentBrowser::render_main_view_pane()
{
    // Rebuild immediately if toolbar or folder tree mutated the index/current_dir earlier this frame
    rebuild_visible_entries_if_dirty();

    if (ImGui::BeginChild("##MainViewPane", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_None))
    {
        if (m_visible_entries.empty())
        {
            ImGui::Spacing();
            if (m_search_query.is_active())
            {
                ImGui::TextDisabled("No matching items.");
            }
            else
            {
                ImGui::TextDisabled("Folder is empty.");
            }
        }
        else if (m_view_mode == ViewMode::Grid)
        {
            render_grid_view();
        }
        else
        {
            render_list_view();
        }

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
        {
            clear_selection();
        }

        if (ImGui::BeginPopupContextWindow("##BgContext", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            render_empty_space_context_menu();
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
}

void ContentBrowser::render_grid_view()
{
    f32 const padding = 10.0f;
    f32 const cell_size = m_tile_size + padding;
    f32 const avail_width = ImGui::GetContentRegionAvail().x;
    s32 column_count = static_cast<s32>(avail_width / cell_size);
    if (column_count < 1)
    {
        column_count = 1;
    }

    f32 const label_height = ImGui::GetTextLineHeight() * 2.2f;
    f32 const tile_height = m_tile_size + label_height;
    bool const show_parent_hint = m_search_query.is_active() && m_search_query.recursive;

    if (ImGui::BeginTable("##ContentGrid", column_count, ImGuiTableFlags_PadOuterX))
    {
        for (std::size_t i = 0; i < m_visible_entries.size(); ++i)
        {
            ContentEntry const& entry = m_visible_entries[i];
            ImGui::TableNextColumn();
            ImGui::PushID(entry.relative_path.c_str());

            bool const selected = is_selected(entry.relative_path);
            ImVec2 const cursor_pos = ImGui::GetCursorScreenPos();
            ImVec2 const tile_rect_size(m_tile_size, tile_height);

            ImGui::InvisibleButton("##TileBtn", tile_rect_size);
            bool const hovered = ImGui::IsItemHovered();
            bool const clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            bool const double_clicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

            if (clicked)
            {
                handle_item_selection(entry, i);
            }
            if (double_clicked)
            {
                open_entry(entry);
            }

            begin_drag_source(entry);
            if (entry.is_directory)
            {
                accept_folder_drop_target(entry);
            }

            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                if (!is_selected(entry.relative_path))
                {
                    m_selected_paths.clear();
                    m_selected_paths.insert(entry.relative_path);
                    m_last_clicked_path = entry.relative_path;
                }
            }

            if (ImGui::BeginPopupContextItem("##TileCtx"))
            {
                if (entry.is_directory)
                {
                    render_folder_context_menu(entry, false);
                }
                else
                {
                    render_file_context_menu(entry);
                }
                ImGui::EndPopup();
            }

            ImVec2 const rect_min = cursor_pos;
            ImVec2 const rect_max(cursor_pos.x + m_tile_size, cursor_pos.y + tile_height);

            if (ImGui::IsRectVisible(rect_min, rect_max))
            {
                ImDrawList* draw_list = ImGui::GetWindowDrawList();

                if (selected)
                {
                    draw_list->AddRectFilled(rect_min, rect_max, IM_COL32(55, 110, 180, 140), 6.0f);
                    draw_list->AddRect(rect_min, rect_max, IM_COL32(100, 165, 240, 255), 6.0f, 0, 1.5f);
                }
                else if (hovered)
                {
                    draw_list->AddRectFilled(rect_min, rect_max, IM_COL32(255, 255, 255, 28), 6.0f);
                }

                f32 const icon_inset = 8.0f;
                ImVec2 const icon_min(rect_min.x + icon_inset, rect_min.y + 6.0f);
                ImVec2 const icon_max(rect_max.x - icon_inset, rect_min.y + m_tile_size - 6.0f);
                ImU32 const accent = asset_type_badge_color(entry.asset_type);

                ThumbnailInfo const* thumb = nullptr;
                if (!entry.is_directory && entry.asset_type == AssetType::Texture)
                {
                    thumb = m_thumbnails.get_or_request(entry.relative_path, entry.absolute_path, entry.last_write_time_seconds);
                }

                if (thumb && !thumb->failed && thumb->texture_id != nullptr && thumb->source_width > 0 && thumb->source_height > 0)
                {
                    draw_list->AddRectFilled(icon_min, icon_max, IM_COL32(30, 32, 38, 255), 4.0f);

                    f32 const box_w = icon_max.x - icon_min.x - 4.0f;
                    f32 const box_h = icon_max.y - icon_min.y - 4.0f;
                    f32 const scale = std::min(box_w / static_cast<f32>(thumb->source_width), box_h / static_cast<f32>(thumb->source_height));
                    f32 const draw_w = static_cast<f32>(thumb->source_width) * scale;
                    f32 const draw_h = static_cast<f32>(thumb->source_height) * scale;
                    ImVec2 const img_min(
                        icon_min.x + (icon_max.x - icon_min.x - draw_w) * 0.5f,
                        icon_min.y + (icon_max.y - icon_min.y - draw_h) * 0.5f);
                    ImVec2 const img_max(img_min.x + draw_w, img_min.y + draw_h);

                    draw_list->AddImage(thumb->texture_id, img_min, img_max);
                    draw_list->AddRect(icon_min, icon_max, IM_COL32(72, 76, 86, 255), 4.0f);
                }
                else if (entry.is_directory)
                {
                    f32 const tab_w = (icon_max.x - icon_min.x) * 0.42f;
                    f32 const tab_h = 8.0f;
                    draw_list->AddRectFilled(icon_min, ImVec2(icon_min.x + tab_w, icon_min.y + tab_h + 4.0f), accent, 3.0f);
                    draw_list->AddRectFilled(ImVec2(icon_min.x, icon_min.y + tab_h), icon_max, accent, 4.0f);

                    char const* badge = asset_type_to_badge(entry.asset_type);
                    ImVec2 const badge_size = ImGui::CalcTextSize(badge);
                    ImVec2 const badge_pos(
                        (icon_min.x + icon_max.x - badge_size.x) * 0.5f,
                        (icon_min.y + icon_max.y - badge_size.y) * 0.5f + 2.0f);
                    draw_list->AddText(badge_pos, IM_COL32(28, 24, 16, 255), badge);
                }
                else
                {
                    draw_list->AddRectFilled(icon_min, icon_max, IM_COL32(46, 48, 56, 255), 5.0f);
                    draw_list->AddRect(icon_min, icon_max, accent, 5.0f, 0, 2.0f);
                    draw_list->AddRectFilled(icon_min, ImVec2(icon_max.x, icon_min.y + 8.0f), accent, 5.0f, ImDrawFlags_RoundCornersTop);

                    char const* badge = asset_type_to_badge(entry.asset_type);
                    ImVec2 const badge_size = ImGui::CalcTextSize(badge);
                    ImVec2 const badge_pos(
                        (icon_min.x + icon_max.x - badge_size.x) * 0.5f,
                        (icon_min.y + icon_max.y - badge_size.y) * 0.5f + 2.0f);
                    draw_list->AddText(badge_pos, IM_COL32(235, 238, 244, 255), badge);
                }

                ImVec2 const text_min(rect_min.x + 4.0f, rect_min.y + m_tile_size);
                ImVec2 const text_max(rect_max.x - 4.0f, rect_max.y - 2.0f);
                draw_list->PushClipRect(text_min, text_max, true);
                draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), text_min, IM_COL32(230, 232, 236, 255),
                    entry.name.c_str(), nullptr, m_tile_size - 8.0f);
                draw_list->PopClipRect();
            }

            if (hovered)
            {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(entry.name.c_str());
                ImGui::TextDisabled("%s", entry.resource_path.c_str());
                if (show_parent_hint && !entry.parent_relative_path.empty())
                {
                    ImGui::TextDisabled("In: %s", entry.parent_relative_path.c_str());
                }
                if (!entry.is_directory)
                {
                    ImGui::TextDisabled("%s  |  %s", asset_type_to_string(entry.asset_type), format_file_size(entry.file_size).c_str());
                }
                ImGui::EndTooltip();
            }

            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void ContentBrowser::render_list_view()
{
    bool const show_path_col = m_search_query.is_active() && m_search_query.recursive;
    s32 const col_count = show_path_col ? 5 : 4;

    ImGuiTableFlags const table_flags =
        ImGuiTableFlags_Sortable |
        ImGuiTableFlags_Resizable |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##ContentListTable", col_count, table_flags))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_WidthStretch, 0.40f, static_cast<ImGuiID>(SortColumn::Name));
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 85.0f, static_cast<ImGuiID>(SortColumn::Type));
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 90.0f, static_cast<ImGuiID>(SortColumn::Size));
        ImGui::TableSetupColumn("Modified", ImGuiTableColumnFlags_WidthFixed, 130.0f, static_cast<ImGuiID>(SortColumn::Modified));
        if (show_path_col)
        {
            ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch, 0.30f, static_cast<ImGuiID>(SortColumn::Path));
        }
        ImGui::TableHeadersRow();

        if (ImGuiTableSortSpecs* sort_specs = ImGui::TableGetSortSpecs(); sort_specs && sort_specs->SpecsDirty)
        {
            if (sort_specs->SpecsCount > 0)
            {
                ImGuiTableColumnSortSpecs const& spec = sort_specs->Specs[0];
                m_sort_column = static_cast<SortColumn>(spec.ColumnUserID);
                m_sort_ascending = (spec.SortDirection == ImGuiSortDirection_Ascending);
                sort_visible_entries();
            }
            sort_specs->SpecsDirty = false;
        }

        for (std::size_t i = 0; i < m_visible_entries.size(); ++i)
        {
            ContentEntry const& entry = m_visible_entries[i];
            ImGui::TableNextRow();
            ImGui::PushID(entry.relative_path.c_str());

            ImGui::TableSetColumnIndex(0);
            bool const selected = is_selected(entry.relative_path);

            ImGuiSelectableFlags const sel_flags = ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick;
            std::string const label = fmt::format("[{}] {}", asset_type_to_badge(entry.asset_type), entry.name);
            if (ImGui::Selectable(label.c_str(), selected, sel_flags))
            {
                handle_item_selection(entry, i);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    open_entry(entry);
                }
            }

            begin_drag_source(entry);
            if (entry.is_directory)
            {
                accept_folder_drop_target(entry);
            }

            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                if (!is_selected(entry.relative_path))
                {
                    m_selected_paths.clear();
                    m_selected_paths.insert(entry.relative_path);
                    m_last_clicked_path = entry.relative_path;
                }
            }

            if (ImGui::BeginPopupContextItem("##RowCtx"))
            {
                if (entry.is_directory)
                {
                    render_folder_context_menu(entry, false);
                }
                else
                {
                    render_file_context_menu(entry);
                }
                ImGui::EndPopup();
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(asset_type_to_string(entry.asset_type));

            ImGui::TableSetColumnIndex(2);
            if (entry.is_directory)
            {
                ImGui::TextDisabled("-");
            }
            else
            {
                ImGui::TextUnformatted(format_file_size(entry.file_size).c_str());
            }

            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(format_timestamp(entry.last_write_time_seconds).c_str());

            if (show_path_col)
            {
                ImGui::TableSetColumnIndex(4);
                ImGui::TextDisabled("%s", entry.parent_relative_path.empty() ? "/" : entry.parent_relative_path.c_str());
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }
}

void ContentBrowser::render_details_pane()
{
    if (ImGui::BeginChild("##DetailsPane", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_None))
    {
        if (m_selected_paths.empty())
        {
            ImGui::TextDisabled("Select an item to view details.");
        }
        else if (m_selected_paths.size() > 1)
        {
            ImGui::Text("%zu items selected", m_selected_paths.size());
        }
        else if (ContentEntry const* entry = find_entry_by_relative_path(*m_selected_paths.begin()); entry)
        {
            ImGui::TextWrapped("%s", entry->name.c_str());
            ImGui::TextDisabled("%s", asset_type_to_string(entry->asset_type));
            ImGui::Separator();

            // Texture preview
            if (!entry->is_directory && entry->asset_type == AssetType::Texture)
            {
                ThumbnailInfo const* thumb = m_thumbnails.get_or_request(entry->relative_path, entry->absolute_path, entry->last_write_time_seconds);
                if (thumb && !thumb->failed && thumb->texture_id != nullptr && thumb->source_width > 0 && thumb->source_height > 0)
                {
                    f32 const max_w = std::max(64.0f, ImGui::GetContentRegionAvail().x - 8.0f);
                    f32 const max_h = 180.0f;
                    f32 const scale = std::min(max_w / static_cast<f32>(thumb->source_width), max_h / static_cast<f32>(thumb->source_height));
                    ImVec2 const img_size(
                        static_cast<f32>(thumb->source_width) * scale,
                        static_cast<f32>(thumb->source_height) * scale);

                    ImGui::Image(thumb->texture_id, img_size);
                    ImGui::TextDisabled("Dimensions: %u x %u", thumb->source_width, thumb->source_height);
                    ImGui::Separator();
                }
            }

            if (!entry->is_directory)
            {
                ImGui::Text("Size: %s", format_file_size(entry->file_size).c_str());
            }
            ImGui::Text("Modified: %s", format_timestamp(entry->last_write_time_seconds).c_str());

            ImGui::Spacing();
            ImGui::TextDisabled("Resource Path:");
            ImGui::TextWrapped("%s", entry->resource_path.c_str());
            if (ImGui::SmallButton("Copy res:/ Path"))
            {
                ImGui::SetClipboardText(entry->resource_path.c_str());
            }

            // Custom handler details sections
            ContentActionContext ctx{
                *entry,
                gather_selected_entries(*entry),
                *this
            };
            m_handlers.render_details_sections(ctx);
        }
    }
    ImGui::EndChild();
}

void ContentBrowser::render_status_bar()
{
    std::size_t const total = m_visible_entries.size();
    std::size_t const selected = m_selected_paths.size();

    if (selected > 0)
    {
        ImGui::TextDisabled("%zu items (%zu selected)", total, selected);
    }
    else
    {
        ImGui::TextDisabled("%zu items", total);
    }

    if (!m_status_error.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.42f, 0.35f, 1.0f), "| %s", m_status_error.c_str());
    }

    std::string right_path;
    if (selected == 1)
    {
        right_path = fmt::format("res:/{}", *m_selected_paths.begin());
    }
    else
    {
        right_path = m_current_dir.empty() ? "res:/" : fmt::format("res:/{}", m_current_dir);
    }

    f32 const text_width = ImGui::CalcTextSize(right_path.c_str()).x;
    f32 const avail = ImGui::GetContentRegionAvail().x;
    if (avail > text_width + 20.0f)
    {
        ImGui::SameLine(ImGui::GetCursorPosX() + avail - text_width);
        ImGui::TextDisabled("%s", right_path.c_str());
    }
}

void ContentBrowser::render_custom_actions(std::vector<ContentContextMenuAction> const& actions, ContentActionContext const& ctx)
{
    if (actions.empty())
    {
        return;
    }

    ImGui::Separator();

    // Render uncategorized actions directly, and group categorized actions into submenus
    std::vector<std::string> categories;
    for (ContentContextMenuAction const& action : actions)
    {
        if (action.category.empty())
        {
            bool const enabled = !action.can_execute || action.can_execute(ctx);
            char const* shortcut = action.shortcut.empty() ? nullptr : action.shortcut.c_str();
            if (ImGui::MenuItem(action.label.c_str(), shortcut, false, enabled) && action.execute)
            {
                action.execute(ctx);
            }
        }
        else if (std::find(categories.begin(), categories.end(), action.category) == categories.end())
        {
            categories.push_back(action.category);
        }
    }

    for (std::string const& cat : categories)
    {
        if (ImGui::BeginMenu(cat.c_str()))
        {
            for (ContentContextMenuAction const& action : actions)
            {
                if (action.category != cat)
                {
                    continue;
                }
                bool const enabled = !action.can_execute || action.can_execute(ctx);
                char const* shortcut = action.shortcut.empty() ? nullptr : action.shortcut.c_str();
                if (ImGui::MenuItem(action.label.c_str(), shortcut, false, enabled) && action.execute)
                {
                    action.execute(ctx);
                }
            }
            ImGui::EndMenu();
        }
    }
}

void ContentBrowser::render_empty_space_context_menu()
{
    ContentDirectoryNode const* dir = m_index.find_directory(m_current_dir);
    if (!dir)
    {
        return;
    }

    if (ImGui::MenuItem("New Folder"))
    {
        begin_new_folder_modal(dir->info.absolute_path, dir->info.relative_path);
    }
    if (ImGui::MenuItem("Refresh", "F5"))
    {
        refresh();
    }

    // Extension actions registered for empty space
    ContentActionContext ctx{
        dir->info,
        { &dir->info },
        *this
    };
    std::vector<ContentContextMenuAction> custom_actions;
    m_handlers.gather_empty_space_actions(ctx, custom_actions);
    render_custom_actions(custom_actions, ctx);

    ImGui::Separator();

    if (ImGui::MenuItem("Reveal in Explorer"))
    {
        if (IO::IPlatformIORef const& io = IO::get(); io)
        {
            io->reveal_in_file_manager(dir->info.absolute_path);
        }
    }
    if (ImGui::MenuItem("Copy res:/ Path"))
    {
        ImGui::SetClipboardText(dir->info.resource_path.c_str());
    }
    if (ImGui::MenuItem("Copy Full Path"))
    {
        std::string const utf8 = path_to_utf8(dir->info.absolute_path);
        ImGui::SetClipboardText(utf8.c_str());
    }
}

void ContentBrowser::render_folder_context_menu(ContentEntry const& folder, bool is_root)
{
    if (ImGui::MenuItem("Open"))
    {
        navigate_to(folder.relative_path, true);
    }
    if (ImGui::MenuItem("New Subfolder"))
    {
        begin_new_folder_modal(folder.absolute_path, folder.relative_path);
    }

    // Extension actions for folders
    ContentActionContext ctx{
        folder,
        gather_selected_entries(folder),
        *this
    };
    std::vector<ContentContextMenuAction> custom_actions;
    m_handlers.gather_context_actions(ctx, custom_actions);
    render_custom_actions(custom_actions, ctx);

    if (!is_root)
    {
        ImGui::Separator();

        if (ImGui::MenuItem("Rename", "F2"))
        {
            begin_rename_modal(folder);
        }
        if (ImGui::MenuItem("Duplicate"))
        {
            duplicate_entry(folder);
        }
        if (ImGui::MenuItem("Delete", "Del"))
        {
            if (m_selected_paths.size() > 1 && is_selected(folder.relative_path))
            {
                begin_delete_modal_for_selection();
            }
            else
            {
                begin_delete_modal_for_entry(folder);
            }
        }
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Reveal in Explorer"))
    {
        if (IO::IPlatformIORef const& io = IO::get(); io)
        {
            io->reveal_in_file_manager(folder.absolute_path);
        }
    }
    if (ImGui::MenuItem("Copy res:/ Path"))
    {
        ImGui::SetClipboardText(folder.resource_path.c_str());
    }
    if (ImGui::MenuItem("Copy Full Path"))
    {
        std::string const utf8 = path_to_utf8(folder.absolute_path);
        ImGui::SetClipboardText(utf8.c_str());
    }
}

void ContentBrowser::render_file_context_menu(ContentEntry const& file)
{
    if (ImGui::MenuItem("Open"))
    {
        open_entry(file);
    }
    if (ImGui::MenuItem("Open in External App"))
    {
        if (IO::IPlatformIORef const& io = IO::get(); io)
        {
            io->open_with_default_app(file.absolute_path);
        }
    }

    // Extension actions from asset handlers & registered actions
    ContentActionContext ctx{
        file,
        gather_selected_entries(file),
        *this
    };
    std::vector<ContentContextMenuAction> custom_actions;
    m_handlers.gather_context_actions(ctx, custom_actions);
    render_custom_actions(custom_actions, ctx);

    ImGui::Separator();

    if (ImGui::MenuItem("Rename", "F2"))
    {
        begin_rename_modal(file);
    }
    if (ImGui::MenuItem("Duplicate"))
    {
        duplicate_entry(file);
    }
    if (ImGui::MenuItem("Delete", "Del"))
    {
        if (m_selected_paths.size() > 1 && is_selected(file.relative_path))
        {
            begin_delete_modal_for_selection();
        }
        else
        {
            begin_delete_modal_for_entry(file);
        }
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Reveal in Explorer"))
    {
        if (IO::IPlatformIORef const& io = IO::get(); io)
        {
            io->reveal_in_file_manager(file.absolute_path);
        }
    }
    if (ImGui::MenuItem("Copy res:/ Path"))
    {
        ImGui::SetClipboardText(file.resource_path.c_str());
    }
    if (ImGui::MenuItem("Copy Full Path"))
    {
        std::string const utf8 = path_to_utf8(file.absolute_path);
        ImGui::SetClipboardText(utf8.c_str());
    }
}

void ContentBrowser::begin_new_folder_modal(std::filesystem::path const& parent_abs, std::string const& parent_rel)
{
    m_modal = {};
    m_modal.open_new_folder = true;
    m_modal.focus_input = true;
    m_modal.target_parent_abs = parent_abs;
    m_modal.target_parent_rel = parent_rel;

    std::string const default_name = ContentFileOps::make_unique_name(parent_abs, "New Folder");
    copy_to_buffer(m_modal.input_buffer, sizeof(m_modal.input_buffer), default_name);
}

void ContentBrowser::begin_rename_modal(ContentEntry const& entry)
{
    m_modal = {};
    m_modal.open_rename = true;
    m_modal.focus_input = true;
    m_modal.target_item_abs = entry.absolute_path;
    m_modal.target_item_rel = entry.relative_path;
    m_modal.target_parent_rel = entry.parent_relative_path;
    m_modal.target_is_directory = entry.is_directory;
    copy_to_buffer(m_modal.input_buffer, sizeof(m_modal.input_buffer), entry.name);
}

void ContentBrowser::begin_delete_modal_for_entry(ContentEntry const& entry)
{
    m_modal = {};
    m_modal.open_delete = true;
    m_modal.delete_targets_abs.push_back(entry.absolute_path);
    m_modal.delete_targets_rel.push_back(entry.relative_path);
    m_modal.delete_contains_directory = entry.is_directory;
}

void ContentBrowser::begin_delete_modal_for_selection()
{
    m_modal = {};
    for (ContentEntry const& entry : m_visible_entries)
    {
        if (is_selected(entry.relative_path))
        {
            m_modal.delete_targets_abs.push_back(entry.absolute_path);
            m_modal.delete_targets_rel.push_back(entry.relative_path);
            if (entry.is_directory)
            {
                m_modal.delete_contains_directory = true;
            }
        }
    }

    if (!m_modal.delete_targets_abs.empty())
    {
        m_modal.open_delete = true;
    }
}

void ContentBrowser::duplicate_entry(ContentEntry const& entry)
{
    FileOpResult const res = ContentFileOps::duplicate_entry(entry.absolute_path);
    if (!res.ok)
    {
        m_status_error = res.error;
        LOG_ERROR(Unknown, "Failed to duplicate '{}': {}", entry.name, res.error);
        return;
    }

    m_status_error.clear();
    m_index.refresh_directory(entry.parent_relative_path);
    m_visible_dirty = true;

    std::string const new_name = path_to_utf8(res.result_path.filename());
    std::string const new_rel = entry.parent_relative_path.empty()
        ? new_name
        : fmt::format("{}/{}", entry.parent_relative_path, new_name);
    m_selected_paths.clear();
    m_selected_paths.insert(new_rel);
    m_last_clicked_path = new_rel;
}

void ContentBrowser::render_modals()
{
    if (m_modal.open_new_folder)
    {
        ImGui::OpenPopup(c_modal_new_folder);
        m_modal.open_new_folder = false;
    }
    if (m_modal.open_rename)
    {
        ImGui::OpenPopup(c_modal_rename);
        m_modal.open_rename = false;
    }
    if (m_modal.open_delete)
    {
        ImGui::OpenPopup(c_modal_delete);
        m_modal.open_delete = false;
    }

    ImVec2 const center = ImGui::GetMainViewport()->GetCenter();

    // New Folder Modal
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(c_modal_new_folder, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Create folder in: %s", m_modal.target_parent_rel.empty() ? "res:/" : fmt::format("res:/{}", m_modal.target_parent_rel).c_str());

        if (m_modal.focus_input)
        {
            ImGui::SetKeyboardFocusHere();
            m_modal.focus_input = false;
        }

        bool submit = ImGui::InputText("##NewFolderName", m_modal.input_buffer, sizeof(m_modal.input_buffer), ImGuiInputTextFlags_EnterReturnsTrue);
        if (!m_modal.error_message.empty())
        {
            ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%s", m_modal.error_message.c_str());
        }

        if (ImGui::Button("Create", ImVec2(100.0f, 0.0f)) || submit)
        {
            FileOpResult const res = ContentFileOps::create_folder(m_modal.target_parent_abs, m_modal.input_buffer);
            if (res.ok)
            {
                m_index.refresh_directory(m_modal.target_parent_rel);
                m_visible_dirty = true;
                std::string const new_rel = m_modal.target_parent_rel.empty()
                    ? std::string(m_modal.input_buffer)
                    : fmt::format("{}/{}", m_modal.target_parent_rel, m_modal.input_buffer);
                m_selected_paths.clear();
                m_selected_paths.insert(new_rel);
                m_last_clicked_path = new_rel;
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_modal.error_message = res.error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Rename Modal
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(c_modal_rename, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        std::string const current_name = path_to_utf8(m_modal.target_item_abs.filename());
        ImGui::Text("Rename '%s':", current_name.c_str());

        if (m_modal.focus_input)
        {
            ImGui::SetKeyboardFocusHere();
            m_modal.focus_input = false;
        }

        bool submit = ImGui::InputText("##RenameInput", m_modal.input_buffer, sizeof(m_modal.input_buffer), ImGuiInputTextFlags_EnterReturnsTrue);
        if (!m_modal.error_message.empty())
        {
            ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%s", m_modal.error_message.c_str());
        }

        if (ImGui::Button("Rename", ImVec2(100.0f, 0.0f)) || submit)
        {
            FileOpResult const res = ContentFileOps::rename_entry(m_modal.target_item_abs, m_modal.input_buffer);
            if (res.ok)
            {
                m_thumbnails.invalidate(m_modal.target_item_rel);

                std::string const new_rel = m_modal.target_parent_rel.empty()
                    ? std::string(m_modal.input_buffer)
                    : fmt::format("{}/{}", m_modal.target_parent_rel, m_modal.input_buffer);

                m_index.refresh_directory(m_modal.target_parent_rel);

                if (m_modal.target_is_directory)
                {
                    if (m_current_dir == m_modal.target_item_rel)
                    {
                        m_current_dir = new_rel;
                    }
                    else if (is_ancestor_of(m_modal.target_item_rel, m_current_dir))
                    {
                        m_current_dir = new_rel + m_current_dir.substr(m_modal.target_item_rel.size());
                    }
                }

                m_selected_paths.clear();
                m_selected_paths.insert(new_rel);
                m_last_clicked_path = new_rel;
                m_visible_dirty = true;
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_modal.error_message = res.error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Delete Confirmation Modal
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(c_modal_delete, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Permanently delete %zu item(s)?", m_modal.delete_targets_abs.size());
        if (m_modal.delete_contains_directory)
        {
            ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.25f, 1.0f), "Warning: Selected folders and all their contents will be deleted.");
        }

        ImGui::Spacing();
        std::size_t const preview_count = std::min<std::size_t>(m_modal.delete_targets_rel.size(), 8);
        for (std::size_t i = 0; i < preview_count; ++i)
        {
            ImGui::BulletText("%s", m_modal.delete_targets_rel[i].c_str());
        }
        if (m_modal.delete_targets_rel.size() > preview_count)
        {
            ImGui::TextDisabled("... and %zu more", m_modal.delete_targets_rel.size() - preview_count);
        }

        if (!m_modal.error_message.empty())
        {
            ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%s", m_modal.error_message.c_str());
        }

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.20f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.25f, 0.25f, 1.0f));
        bool const confirm = ImGui::Button("Delete", ImVec2(100.0f, 0.0f));
        ImGui::PopStyleColor(2);

        if (confirm)
        {
            FileOpResult const res = ContentFileOps::delete_entries(m_modal.delete_targets_abs);
            for (std::string const& rel : m_modal.delete_targets_rel)
            {
                m_thumbnails.invalidate(rel);
            }
            m_index.rebuild(m_index.get_root_path());

            while (!m_current_dir.empty() && !m_index.find_directory(m_current_dir))
            {
                m_current_dir = get_parent_relative_path(m_current_dir);
            }

            clear_selection();
            m_visible_dirty = true;

            if (res.ok)
            {
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_modal.error_message = res.error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
