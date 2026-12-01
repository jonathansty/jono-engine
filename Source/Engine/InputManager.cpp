#include "engine.pch.h"
#include "InputManager.h"

#include "GameEngine.h"

// Only enable when debugging the input manager
#define VERBOSE_LOGGING 0

static bool is_mouse_event(SDL_Event const& msg)
{
    return msg.type == SDL_MOUSEBUTTONDOWN || msg.type == SDL_MOUSEBUTTONUP || msg.type == SDL_MOUSEWHEEL || msg.type == SDL_MOUSEMOTION;
}

static bool is_key_event(SDL_Event const& msg)
{
    return msg.type == SDL_KEYDOWN || msg.type == SDL_KEYUP;
}

bool InputManager::handle_events(SDL_Event& e)
{
    if (is_key_event(e))
    {
        std::size_t const idx = static_cast<std::size_t>(e.type - SDL_KEYDOWN);
        if (idx < m_key_handlers.size() && m_key_handlers[idx])
        {
            m_key_handlers[idx](e);
        }
        else
        {
            LOG_WARNING(Input, "Unhandled key event type: {}", e.type);
        }

        return false;
    }
    else if (is_mouse_event(e))
    {
        std::size_t const idx = static_cast<std::size_t>(e.type - SDL_MOUSEMOTION);
        if (idx < m_mouse_handlers.size() && m_mouse_handlers[idx])
        {
            m_mouse_handlers[idx](e);
        }
        else if (e.type != SDL_MOUSEMOTION)
        {
            LOG_WARNING(Input, "Unhandled mouse event type: {}", e.type);
        }

        return false;
    }

    return false;
}

void InputManager::register_key_handler(u32 msg, KeyHandler handler)
{
    register_key_handler(std::vector<u32>{ msg }, handler);
}

void InputManager::register_key_handler(std::vector<u32> const& msgs, KeyHandler handler)
{
    std::for_each(msgs.begin(), msgs.end(), [this, handler](u32 msg)
        { m_key_handlers[msg - SDL_KEYDOWN] = handler; });
}

void InputManager::register_mouse_handler(u32 msg, MouseHandler handler)
{
    register_mouse_handler(std::vector<u32>{ msg }, handler);
}

void InputManager::register_mouse_handler(std::vector<u32> const& msgs, MouseHandler handler)
{
    std::for_each(msgs.begin(), msgs.end(), [this, handler](u32 msg)
        { m_mouse_handlers[msg - SDL_MOUSEMOTION] = handler; });
}

InputManager::InputManager() = default;

InputManager::~InputManager() = default;

void InputManager::init()
{
    auto handle_base_keys = [this](SDL_Event& e)
    {
#if VERBOSE_LOGGING
        LOG_INFO(Input, "VK: {} | Scan: {} | repeat ({}): {} | up: {}", vk_code, scan_code, repeat_flag ? "Y" : "N", repeat_count, up_flag);
#endif
        std::size_t const scancode = static_cast<std::size_t>(e.key.keysym.scancode);
        if (scancode >= m_keys.size())
        {
            LOG_WARNING(Input, "Unhandled key action: scancode={} state={}", scancode, e.key.state);
            return;
        }
        m_keys[scancode].pressed = e.key.state == SDL_PRESSED;
    };
    register_key_handler({ SDL_KEYDOWN, SDL_KEYUP }, handle_base_keys);

    auto handle_mbuttons = [this](SDL_Event& e)
    {
        std::size_t const button = static_cast<std::size_t>(e.button.button);
        if (button >= m_mouse_buttons.size())
        {
            LOG_WARNING(Input, "Unhandled mouse button action: button={} state={}", button, e.button.state);
            return;
        }
        m_mouse_buttons[button].pressed = e.button.state == SDL_PRESSED;
#if VERBOSE_LOGGING
        LOG_INFO(Input, "B0: {} | B1: {} | B2: {} | B3: {} | B4: {}",
            m_mouse_buttons[0].pressed,
            m_mouse_buttons[1].pressed,
            m_mouse_buttons[2].pressed,
            m_mouse_buttons[3].pressed,
            m_mouse_buttons[4].pressed);
#endif
    };
    register_mouse_handler(
        {
            SDL_MOUSEBUTTONDOWN,
            SDL_MOUSEBUTTONUP,
        },
        handle_mbuttons);

    register_mouse_handler(SDL_MOUSEWHEEL, [this](SDL_Event& e)
        {
            m_mouse_wheel = e.wheel.preciseY;
#if VERBOSE_LOGGING
            LOG_INFO(Input, "Wheel: {}", m_mouse_wheel);
#endif
        });
}

void InputManager::update()
{
    for (KeyState& it : m_keys)
    {
        it.prev_pressed = it.pressed;
    }

    for (KeyState& button : m_mouse_buttons)
    {
        button.prev_pressed = button.pressed;
    }

    // Update the previous mouse position
    m_mouse_pos[c_prev_frame] = m_mouse_pos[c_curr_frame];

    int x = 0;
    int y = 0;
    SDL_GetMouseState(&x, &y);
    m_mouse_pos[c_curr_frame] = { x, y };
    m_mouse_delta = m_mouse_pos[c_curr_frame] - m_mouse_pos[c_prev_frame];

    // Reset scroll wheel delta
    m_mouse_wheel = 0.0f;
}

bool InputManager::is_key_down(KeyCode key) const
{
    SDL_Scancode code = SDL_GetScancodeFromKey(static_cast<SDL_KeyCode>(key));
    return m_keys[code].pressed;
}

bool InputManager::is_mouse_button_down(int button) const
{
    if (button < 0 || static_cast<std::size_t>(button) >= m_mouse_buttons.size())
    {
        return false;
    }
    return m_mouse_buttons[static_cast<std::size_t>(button)].pressed;
}

bool InputManager::is_key_pressed(KeyCode key) const
{
    SDL_Scancode code = SDL_GetScancodeFromKey(static_cast<SDL_KeyCode>(key));
    return m_keys[code].pressed && !m_keys[code].prev_pressed;
}

bool InputManager::is_mouse_button_pressed(int button) const
{
    if (button < 0 || static_cast<std::size_t>(button) >= m_mouse_buttons.size())
    {
        return false;
    }
    KeyState const& button_state = m_mouse_buttons[static_cast<std::size_t>(button)];
    return button_state.pressed && !button_state.prev_pressed;
}

bool InputManager::is_key_released(KeyCode key) const
{
    SDL_Scancode code = SDL_GetScancodeFromKey(static_cast<SDL_KeyCode>(key));
    KeyState const& state = m_keys[code];
    return !state.pressed && state.prev_pressed;
}

bool InputManager::is_mouse_button_released(int button) const
{
    if (button < 0 || static_cast<std::size_t>(button) >= m_mouse_buttons.size())
    {
        return false;
    }
    KeyState const& button_state = m_mouse_buttons[static_cast<std::size_t>(button)];
    return !button_state.pressed && button_state.prev_pressed;
}

void InputManager::set_cursor_visible(bool visible)
{
    m_capture_mouse = !visible;
    SDL_ShowCursor(visible);
}
