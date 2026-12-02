#pragma once
// SDL events as ui::Event (phase 2.2b). Header only: the ui library does not depend on SDL, the game and the
// prototypes that do include this. `pixel_density` turns SDL's window coordinates into framebuffer pixels
// (SDL_GetWindowPixelDensity; 1.5 on a Windows display at 150%).

#include <optional>
#include <string>

#include <SDL3/SDL.h>

#include "ui/context.hpp"

namespace aeternum::ui {

[[nodiscard]] inline Key key_from_sdl(SDL_Keycode k) {
    switch (k) {
        case SDLK_TAB: return Key::Tab;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return Key::Enter;
        case SDLK_SPACE: return Key::Space;
        case SDLK_ESCAPE: return Key::Escape;
        case SDLK_LEFT: return Key::Left;
        case SDLK_RIGHT: return Key::Right;
        case SDLK_UP: return Key::Up;
        case SDLK_DOWN: return Key::Down;
        case SDLK_HOME: return Key::Home;
        case SDLK_END: return Key::End;
        case SDLK_PAGEUP: return Key::PageUp;
        case SDLK_PAGEDOWN: return Key::PageDown;
        case SDLK_BACKSPACE: return Key::Backspace;
        case SDLK_DELETE: return Key::Delete;
        default: return Key::None;
    }
}

// A key press as a chord of ui::Shortcuts (the key names of ui/shortcuts.hpp); an empty key when it has no name there.
[[nodiscard]] inline Chord chord_from_sdl(SDL_Keycode k, SDL_Keymod mod) {
    Chord c;
    c.ctrl = (mod & SDL_KMOD_CTRL) != 0, c.shift = (mod & SDL_KMOD_SHIFT) != 0, c.alt = (mod & SDL_KMOD_ALT) != 0;
    if (k >= SDLK_0 && k <= SDLK_9) c.key = std::string(1, static_cast<char>('0' + (k - SDLK_0)));
    else if (k >= SDLK_A && k <= SDLK_Z) c.key = std::string(1, static_cast<char>('A' + (k - SDLK_A)));
    else if (k >= SDLK_F1 && k <= SDLK_F12) c.key = "F" + std::to_string(1 + (k - SDLK_F1));
    else {
        switch (k) {
            case SDLK_SPACE: c.key = "Space"; break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER: c.key = "Enter"; break;
            case SDLK_ESCAPE: c.key = "Escape"; break;
            case SDLK_BACKSPACE: c.key = "Backspace"; break;
            case SDLK_DELETE: c.key = "Delete"; break;
            case SDLK_PAGEUP: c.key = "PageUp"; break;
            case SDLK_PAGEDOWN: c.key = "PageDown"; break;
            case SDLK_LEFT: c.key = "Left"; break;
            case SDLK_RIGHT: c.key = "Right"; break;
            case SDLK_UP: c.key = "Up"; break;
            case SDLK_DOWN: c.key = "Down"; break;
            case SDLK_EQUALS:
            case SDLK_PLUS:
            case SDLK_KP_PLUS: c.key = "Plus"; break;
            case SDLK_MINUS:
            case SDLK_KP_MINUS: c.key = "Minus"; break;
            case SDLK_TAB: c.key = "Tab"; break;
            case SDLK_HOME: c.key = "Home"; break;
            case SDLK_END: c.key = "End"; break;
            default: break;
        }
    }
    return c;
}

[[nodiscard]] inline std::optional<Event> event_from_sdl(const SDL_Event& e, float pixel_density) {
    Event out;
    const auto button = [](Uint8 b) { return b == SDL_BUTTON_RIGHT ? MouseButton::Right : b == SDL_BUTTON_MIDDLE ? MouseButton::Middle : MouseButton::Left; };
    switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION:
            out.type = Event::Type::MouseMove;
            out.x = e.motion.x * pixel_density, out.y = e.motion.y * pixel_density;
            return out;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            out.type = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Event::Type::MouseDown : Event::Type::MouseUp;
            out.x = e.button.x * pixel_density, out.y = e.button.y * pixel_density;
            out.button = button(e.button.button);
            return out;
        case SDL_EVENT_MOUSE_WHEEL:
            out.type = Event::Type::Wheel;
            out.x = e.wheel.mouse_x * pixel_density, out.y = e.wheel.mouse_y * pixel_density;
            out.wheel = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
            return out;
        case SDL_EVENT_KEY_DOWN:
            out.type = Event::Type::KeyDown;
            out.key = key_from_sdl(e.key.key);
            out.shift = (e.key.mod & SDL_KMOD_SHIFT) != 0;
            if ((e.key.mod & SDL_KMOD_CTRL) != 0) {  // phase 2.14: the editing chords of a text field
                if (e.key.key == SDLK_A) out.key = Key::SelectAll;
                else if (e.key.key == SDLK_C) out.key = Key::Copy;
                else if (e.key.key == SDLK_X) out.key = Key::Cut;
                else if (e.key.key == SDLK_V) out.key = Key::Paste;
            }
            return out;
        case SDL_EVENT_TEXT_INPUT:  // phase 2.13: text fields
            out.type = Event::Type::TextInput;
            out.text = e.text.text != nullptr ? e.text.text : "";
            return out;
        default:
            return std::nullopt;
    }
}

}  // namespace aeternum::ui
