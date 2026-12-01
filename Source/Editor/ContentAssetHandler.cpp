#include "editor.pch.h"
#include "ContentAssetHandler.h"

#include "ContentBrowser.h"
#include "core/Logging.h"

#include <algorithm>

void ContentAssetHandlerRegistry::register_handler(std::shared_ptr<IContentAssetHandler> handler)
{
    if (!handler)
    {
        return;
    }

    m_handlers.push_back(std::move(handler));
    std::stable_sort(m_handlers.begin(), m_handlers.end(),
        [](std::shared_ptr<IContentAssetHandler> const& a, std::shared_ptr<IContentAssetHandler> const& b)
        {
            return a->get_priority() > b->get_priority();
        });
}

void ContentAssetHandlerRegistry::unregister_handler(IContentAssetHandler const* handler)
{
    m_handlers.erase(
        std::remove_if(m_handlers.begin(), m_handlers.end(),
            [handler](std::shared_ptr<IContentAssetHandler> const& item)
            {
                return item.get() == handler;
            }),
        m_handlers.end());
}

void ContentAssetHandlerRegistry::register_context_action(u32 asset_type_mask, ContentContextMenuAction action)
{
    unregister_context_action(action.id);
    m_context_actions.push_back(RegisteredAction{ asset_type_mask, std::move(action) });
}

void ContentAssetHandlerRegistry::unregister_context_action(std::string const& action_id)
{
    if (action_id.empty())
    {
        return;
    }
    m_context_actions.erase(
        std::remove_if(m_context_actions.begin(), m_context_actions.end(),
            [&action_id](RegisteredAction const& item)
            {
                return item.action.id == action_id;
            }),
        m_context_actions.end());
}

void ContentAssetHandlerRegistry::register_empty_space_action(ContentContextMenuAction action)
{
    unregister_empty_space_action(action.id);
    m_empty_space_actions.push_back(std::move(action));
}

void ContentAssetHandlerRegistry::unregister_empty_space_action(std::string const& action_id)
{
    if (action_id.empty())
    {
        return;
    }
    m_empty_space_actions.erase(
        std::remove_if(m_empty_space_actions.begin(), m_empty_space_actions.end(),
            [&action_id](ContentContextMenuAction const& item)
            {
                return item.id == action_id;
            }),
        m_empty_space_actions.end());
}

bool ContentAssetHandlerRegistry::dispatch_open(ContentActionContext const& ctx) const
{
    for (std::shared_ptr<IContentAssetHandler> const& handler : m_handlers)
    {
        if (handler->can_handle(ctx.primary_entry) && handler->on_open(ctx))
        {
            return true;
        }
    }
    return false;
}

void ContentAssetHandlerRegistry::gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const
{
    for (std::shared_ptr<IContentAssetHandler> const& handler : m_handlers)
    {
        if (handler->can_handle(ctx.primary_entry))
        {
            handler->gather_context_actions(ctx, out_actions);
        }
    }

    u32 const entry_bit = asset_type_bit(ctx.primary_entry.asset_type);
    for (RegisteredAction const& reg : m_context_actions)
    {
        if ((reg.asset_type_mask & entry_bit) != 0)
        {
            out_actions.push_back(reg.action);
        }
    }
}

void ContentAssetHandlerRegistry::gather_empty_space_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const
{
    for (ContentContextMenuAction const& action : m_empty_space_actions)
    {
        out_actions.push_back(action);
    }
}

void ContentAssetHandlerRegistry::render_details_sections(ContentActionContext const& ctx) const
{
    for (std::shared_ptr<IContentAssetHandler> const& handler : m_handlers)
    {
        if (handler->can_handle(ctx.primary_entry))
        {
            handler->render_details_section(ctx);
        }
    }
}

namespace
{

class DefaultSceneAssetHandler final : public IContentAssetHandler
{
public:
    bool can_handle(ContentEntry const& entry) const override
    {
        return !entry.is_directory && entry.asset_type == AssetType::Scene;
    }

    s32 get_priority() const override { return -100; }

    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const override
    {
        out_actions.push_back(ContentContextMenuAction{
            .id = "default.scene.log_info",
            .label = "Log Scene Path",
            .shortcut = {},
            .category = "Scene",
            .can_execute = nullptr,
            .execute = [](ContentActionContext const& action_ctx)
            {
                LOG_INFO(Unknown, "Scene asset: {}", action_ctx.primary_entry.resource_path);
            }
        });
    }
};

class DefaultModelAssetHandler final : public IContentAssetHandler
{
public:
    bool can_handle(ContentEntry const& entry) const override
    {
        return !entry.is_directory && entry.asset_type == AssetType::Model;
    }

    s32 get_priority() const override { return -100; }

    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const override
    {
        out_actions.push_back(ContentContextMenuAction{
            .id = "default.model.spawn_placeholder",
            .label = "Spawn in Scene (Not Wired)",
            .shortcut = {},
            .category = "Model",
            .can_execute = [](ContentActionContext const&) { return false; },
            .execute = [](ContentActionContext const& action_ctx)
            {
                LOG_INFO(Unknown, "Spawn model requested: {}", action_ctx.primary_entry.resource_path);
            }
        });
    }
};

class DefaultMaterialAssetHandler final : public IContentAssetHandler
{
public:
    bool can_handle(ContentEntry const& entry) const override
    {
        return !entry.is_directory && entry.asset_type == AssetType::Material;
    }

    s32 get_priority() const override { return -100; }

    void gather_context_actions(ContentActionContext const& ctx, std::vector<ContentContextMenuAction>& out_actions) const override
    {
        out_actions.push_back(ContentContextMenuAction{
            .id = "default.material.inspect",
            .label = "Inspect Material (Not Wired)",
            .shortcut = {},
            .category = "Material",
            .can_execute = [](ContentActionContext const&) { return false; },
            .execute = [](ContentActionContext const& action_ctx)
            {
                LOG_INFO(Unknown, "Inspect material requested: {}", action_ctx.primary_entry.resource_path);
            }
        });
    }
};

} // namespace

void register_default_content_handlers(ContentAssetHandlerRegistry& registry)
{
    registry.register_handler(std::make_shared<DefaultSceneAssetHandler>());
    registry.register_handler(std::make_shared<DefaultModelAssetHandler>());
    registry.register_handler(std::make_shared<DefaultMaterialAssetHandler>());
}
