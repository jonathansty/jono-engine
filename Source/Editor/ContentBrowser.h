#pragma once

#include "ContentAssetHandler.h"
#include "ContentIndex.h"
#include "ThumbnailCache.h"

#include <chrono>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

constexpr char const* c_content_asset_drag_drop_type = "CONTENT_BROWSER_ASSET";

struct ContentAssetDragPayload
{
    AssetType asset_type = AssetType::Unknown;
    char resource_path[512]{};
};

class ENGINE_API ContentBrowser final
{
public:
    enum class ViewMode : u8
    {
        Grid,
        List
    };

    using OpenAssetCallback = std::function<void(std::string const& resource_path, AssetType type)>;

    ContentBrowser() = default;
    ~ContentBrowser();

    ContentBrowser(ContentBrowser const&) = delete;
    ContentBrowser& operator=(ContentBrowser const&) = delete;

    void init(std::filesystem::path const& root_path);
    void refresh();

    void render(ImGuiID* dock_id = nullptr);

    bool is_open() const { return m_is_open; }
    void set_open(bool open) { m_is_open = open; }
    void toggle_open() { m_is_open = !m_is_open; }

    ContentAssetHandlerRegistry& get_handler_registry() { return m_handlers; }
    ContentAssetHandlerRegistry const& get_handler_registry() const { return m_handlers; }

    void set_on_open_asset(OpenAssetCallback callback) { m_on_open_asset = std::move(callback); }

    // Open an asset by its res:/ path (e.g. from a Viewport drag-and-drop target).
    bool open_resource_path(std::string const& resource_path);

private:
    enum class SortColumn : u8
    {
        Name,
        Type,
        Size,
        Modified,
        Path
    };

    struct ModalState
    {
        bool open_new_folder = false;
        bool open_rename = false;
        bool open_delete = false;
        bool focus_input = false;

        std::filesystem::path target_parent_abs;
        std::string target_parent_rel;
        std::filesystem::path target_item_abs;
        std::string target_item_rel;
        bool target_is_directory = false;

        std::vector<std::filesystem::path> delete_targets_abs;
        std::vector<std::string> delete_targets_rel;
        bool delete_contains_directory = false;

        char input_buffer[256]{};
        std::string error_message;
    };

    // Navigation
    void navigate_to(std::string const& relative_dir, bool record_history = true);
    void navigate_back();
    void navigate_forward();
    void navigate_up();
    bool can_navigate_back() const;
    bool can_navigate_forward() const;
    bool can_navigate_up() const;

    // UI sections
    void render_toolbar();
    void render_breadcrumbs();
    void render_search_and_filters();
    void render_folder_tree_pane();
    void render_folder_tree_node(ContentDirectoryNode const& node, bool is_root);
    void render_main_view_pane();
    void render_grid_view();
    void render_list_view();
    void render_details_pane();
    void render_status_bar();

    // Context menus & modals
    void render_custom_actions(std::vector<ContentContextMenuAction> const& actions, ContentActionContext const& ctx);
    void render_empty_space_context_menu();
    void render_folder_context_menu(ContentEntry const& folder, bool is_root);
    void render_file_context_menu(ContentEntry const& file);
    void render_modals();

    // Drag and drop
    void begin_drag_source(ContentEntry const& entry);
    void accept_folder_drop_target(ContentEntry const& dest_folder);

    // Selection & actions
    void handle_keyboard_shortcuts();
    void handle_item_selection(ContentEntry const& entry, std::size_t visible_index);
    void clear_selection();
    bool is_selected(std::string const& relative_path) const;
    ContentEntry const* find_entry_by_relative_path(std::string const& relative_path) const;
    std::vector<ContentEntry const*> gather_selected_entries(ContentEntry const& primary_entry) const;
    void open_entry(ContentEntry const& entry);

    void begin_new_folder_modal(std::filesystem::path const& parent_abs, std::string const& parent_rel);
    void begin_rename_modal(ContentEntry const& entry);
    void begin_delete_modal_for_selection();
    void begin_delete_modal_for_entry(ContentEntry const& entry);
    void duplicate_entry(ContentEntry const& entry);

    // Filtered / sorted view cache
    void rebuild_visible_entries_if_dirty();
    void sort_visible_entries();

    // Auto-refresh filesystem watcher
    void start_filesystem_watcher();
    void stop_filesystem_watcher();
    void poll_filesystem_watcher();

    ContentIndex m_index;
    ContentAssetHandlerRegistry m_handlers;
    ThumbnailCache m_thumbnails;
    bool m_initialized = false;
    bool m_is_open = true;
    bool m_show_details = false;

    // Navigation state
    std::string m_current_dir;
    std::string m_pending_reveal_dir;
    std::vector<std::string> m_history;
    s32 m_history_index = -1;

    // Selection state
    std::unordered_set<std::string> m_selected_paths;
    std::string m_last_clicked_path;

    // Drag-and-drop internal state
    std::vector<std::filesystem::path> m_dragged_paths_abs;
    std::vector<std::string> m_dragged_paths_rel;

    // View & search state
    ViewMode m_view_mode = ViewMode::Grid;
    f32 m_tile_size = 96.0f;
    char m_search_buffer[256]{};
    bool m_focus_search_requested = false;
    ContentSearchQuery m_search_query;

    // Cached visible items (stored by value so m_index rebuilds mid-frame can never dangle pointers)
    std::vector<ContentEntry> m_visible_entries;
    bool m_visible_dirty = true;
    u64 m_cached_index_version = 0;
    SortColumn m_sort_column = SortColumn::Name;
    bool m_sort_ascending = true;

    // Status message (transient error/info feedback)
    std::string m_status_error;

    // Auto-refresh watcher state
    void* m_watch_handle = nullptr;
    bool m_watch_dirty = false;
    std::chrono::steady_clock::time_point m_watch_dirty_since{};

    // Modals & callbacks
    ModalState m_modal;
    OpenAssetCallback m_on_open_asset;
};
