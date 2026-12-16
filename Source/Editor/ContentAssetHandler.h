#pragma once

#include "ContentIndex.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class ContentBrowser;

struct ContentActionContext
{
    ContentEntry const& primary_entry;
    std::vector<ContentEntry const*> selected_entries;
    ContentBrowser& browser;
};

struct ContentContextMenuAction
{
    std::string id;
    std::string label;
    std::string shortcut;
    std::string category;
    std::function<bool(ContentActionContext const&)> can_execute;
    std::function<void(ContentActionContext const&)> execute;
};

class ENGINE_API IContentAssetHandler
{
public:
    virtual ~IContentAssetHandler() = default;

    // Return true if this handler applies to the given entry.
    virtual bool can_handle(ContentEntry const& entry) const = 0;

    // Higher priority handlers are evaluated first for on_open().
    virtual s32 get_priority() const { return 0; }

    // Called on double-click or "Open". Return true to consume the open action;
    // return false to fall through to lower-priority handlers or the OS default app.
    virtual bool on_open(ContentActionContext const& ctx) { return false; }

    // Append custom right-click context menu actions for this entry.
    virtual void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const {}

    // Optional: render extra ImGui widgets inside the Details drawer for this entry.
    virtual void render_details_section(ContentActionContext const& ctx) {}
};

class ENGINE_API ContentAssetHandlerRegistry final
{
public:
    ContentAssetHandlerRegistry() = default;
    ~ContentAssetHandlerRegistry() = default;

    void register_handler(std::shared_ptr<IContentAssetHandler> handler);
    void unregister_handler(IContentAssetHandler const* handler);

    // Lightweight extension API: register a standalone right-click action for matching asset types.
    void register_context_action(u32 asset_type_mask, ContentContextMenuAction action);
    void unregister_context_action(std::string const& action_id);

    // Register a right-click action shown on empty space in a folder (e.g. "Create Material...").
    void register_empty_space_action(ContentContextMenuAction action);
    void unregister_empty_space_action(std::string const& action_id);

    // Dispatch double-click / "Open" through matching handlers by priority.
    bool dispatch_open(ContentActionContext const& ctx) const;

    // Gather all custom context menu actions from handlers + standalone registrations.
    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const;

    // Gather all custom empty-space context menu actions.
    void gather_empty_space_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const;

    // Render custom details drawer sections from all matching handlers.
    void render_details_sections(ContentActionContext const& ctx) const;

private:
    struct RegisteredAction
    {
        u32 asset_type_mask = c_all_asset_types_mask;
        ContentContextMenuAction action;
    };

    std::vector<std::shared_ptr<IContentAssetHandler>> m_handlers;
    std::vector<RegisteredAction> m_context_actions;
    std::vector<ContentContextMenuAction> m_empty_space_actions;
};

// Registers built-in skeleton handlers for engine asset types (.scene, .glb/.gltf, .material, .slang).
ENGINE_API void register_default_content_handlers(ContentAssetHandlerRegistry& registry);
