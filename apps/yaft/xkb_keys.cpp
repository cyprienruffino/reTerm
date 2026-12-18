#include "xkb_keys.h"

#include "layout.h"

#include <algorithm>
#include <cctype>
#include <iostream>

#include <linux/input-event-codes.h>

#ifdef YAFT_XKB
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

#include <cstdio>
#endif

namespace {
// xkb key codes are Linux ones shifted by 8, as in X11
constexpr int xkbKeycodeOffset = 8;
} // namespace

std::string
xkbLayoutForLanguage(std::string_view language) {
  std::string layout(language);
  std::transform(layout.begin(), layout.end(), layout.begin(), [](char c) {
    return char(std::tolower(static_cast<unsigned char>(c)));
  });
  // xkeyboard-config names layouts by country, but for a few
  if (layout == "uk" || layout == "en") {
    return "gb";
  }
  if (layout.empty()) {
    return "us";
  }
  return layout;
}

std::optional<std::filesystem::path>
findXkbData() {
  std::error_code err;
  const auto exe = std::filesystem::read_symlink("/proc/self/exe", err);
  if (err) {
    return std::nullopt;
  }
  auto dir = exe.parent_path() / "xkb";
  if (!std::filesystem::is_directory(dir / "symbols", err)) {
    return std::nullopt;
  }
  return dir;
}

int
XkbKeys::pcKeyCode(int keyCode) const {
  // The ISO folios have no key left of 1 (Esc is there), and send its code
  // for the key left of Enter (£ on the French one), whose code goes to the
  // key right of left Shift (<>), which has no code of its own.
  if (isoFolio) {
    if (keyCode == KEY_GRAVE) {
      return KEY_BACKSLASH;
    }
    if (keyCode == KEY_BACKSLASH) {
      return KEY_102ND;
    }
  }
  return keyCode;
}

#ifdef YAFT_XKB

struct XkbKeys::Impl {
  xkb_context* context = nullptr;
  xkb_keymap* keymap = nullptr;
  xkb_state* state = nullptr;
  xkb_compose_table* composeTable = nullptr;
  xkb_compose_state* compose = nullptr;

  ~Impl() {
    xkb_compose_state_unref(compose);
    xkb_compose_table_unref(composeTable);
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);
  }
};

std::unique_ptr<XkbKeys>
XkbKeys::create(const std::filesystem::path& dataDir,
                const std::string& layout,
                bool isoFolio) {
  auto impl = std::make_unique<Impl>();
  impl->context = xkb_context_new(xkb_context_flags(
    XKB_CONTEXT_NO_DEFAULT_INCLUDES | XKB_CONTEXT_NO_ENVIRONMENT_NAMES));
  if (impl->context == nullptr ||
      xkb_context_include_path_append(impl->context, dataDir.c_str()) == 0) {
    return nullptr;
  }

  const xkb_rule_names names = {
    .rules = "evdev",
    .model = "pc105",
    .layout = layout.c_str(),
    .variant = "",
    .options = "",
  };
  impl->keymap = xkb_keymap_new_from_names(
    impl->context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
  if (impl->keymap == nullptr) {
    std::cerr << "xkb: no layout " << layout << "\n";
    return nullptr;
  }
  impl->state = xkb_state_new(impl->keymap);

  // Dead keys: without the Compose file, keys still work but accents don't
  const auto composePath = dataDir / "Compose";
  if (FILE* file = fopen(composePath.c_str(), "r"); file != nullptr) {
    impl->composeTable =
      xkb_compose_table_new_from_file(impl->context,
                                      file,
                                      "C",
                                      XKB_COMPOSE_FORMAT_TEXT_V1,
                                      XKB_COMPOSE_COMPILE_NO_FLAGS);
    fclose(file);
  }
  if (impl->composeTable != nullptr) {
    impl->compose =
      xkb_compose_state_new(impl->composeTable, XKB_COMPOSE_STATE_NO_FLAGS);
  }

  return std::unique_ptr<XkbKeys>(
    new XkbKeys(std::move(impl), layout, isoFolio));
}

namespace {
int
specialKey(xkb_keysym_t sym) {
  switch (sym) {
    case XKB_KEY_Escape:
      return Escape;
    case XKB_KEY_Tab:
    case XKB_KEY_ISO_Left_Tab:
      return Tab;
    case XKB_KEY_BackSpace:
      return Backspace;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
      return Enter;
    case XKB_KEY_Delete:
    case XKB_KEY_KP_Delete:
      return Del;
    case XKB_KEY_Home:
      return Home;
    case XKB_KEY_End:
      return End;
    case XKB_KEY_Left:
      return Left;
    case XKB_KEY_Up:
      return Up;
    case XKB_KEY_Right:
      return Right;
    case XKB_KEY_Down:
      return Down;
    case XKB_KEY_Page_Up:
      return PageUp;
    case XKB_KEY_Page_Down:
      return PageDown;
    default:
      return 0;
  }
}
} // namespace

std::optional<XkbKeys::Key>
XkbKeys::press(int keyCode, bool repeat) {
  const xkb_keycode_t code = pcKeyCode(keyCode) + xkbKeycodeOffset;
  auto* state = impl->state;

  // The symbol comes from the state before the key itself changes it
  auto sym = xkb_state_key_get_one_sym(state, code);
  if (!repeat) {
    xkb_state_update_key(state, code, XKB_KEY_DOWN);
  }
  // Modifiers (Shift, AltGr, Caps Lock...) don't repeat, and type nothing
  if (xkb_keymap_key_repeats(impl->keymap, code) == 0) {
    return std::nullopt;
  }

  const auto active = [state](const char* mod) {
    return xkb_state_mod_name_is_active(state, mod, XKB_STATE_MODS_EFFECTIVE) >
           0;
  };
  const bool shift = active(XKB_MOD_NAME_SHIFT);
  const bool ctrl = active(XKB_MOD_NAME_CTRL);
  const bool alt = active(XKB_MOD_NAME_ALT);

  if (const auto special = specialKey(sym); special != 0) {
    if (impl->compose != nullptr) {
      xkb_compose_state_reset(impl->compose);
    }
    return Key{ special, shift, alt, ctrl };
  }

  // Dead keys wait for the next key, which may make an accented letter
  if (impl->compose != nullptr &&
      xkb_compose_state_feed(impl->compose, sym) == XKB_COMPOSE_FEED_ACCEPTED) {
    switch (xkb_compose_state_get_status(impl->compose)) {
      case XKB_COMPOSE_COMPOSING:
        return std::nullopt;
      case XKB_COMPOSE_CANCELLED:
        xkb_compose_state_reset(impl->compose);
        return std::nullopt;
      case XKB_COMPOSE_COMPOSED:
        sym = xkb_compose_state_get_one_sym(impl->compose);
        xkb_compose_state_reset(impl->compose);
        break;
      case XKB_COMPOSE_NOTHING:
        break;
    }
  }

  // The character before Ctrl turns it into a control code: Ctrl+C is sent
  // as C with Ctrl, on whatever key the layout has C.
  const auto c = int(xkb_keysym_to_utf32(sym));
  if (c == 0) {
    return std::nullopt;
  }
  if (c < 0x80 && std::isalpha(c) != 0) {
    return Key{ std::toupper(c), std::isupper(c) != 0, alt, ctrl };
  }
  return Key{ c, false, alt, ctrl };
}

void
XkbKeys::release(int keyCode) {
  xkb_state_update_key(
    impl->state, pcKeyCode(keyCode) + xkbKeycodeOffset, XKB_KEY_UP);
}

#else // no xkbcommon: physical keyboards use the keymaps of keymap.h

struct XkbKeys::Impl {};

std::unique_ptr<XkbKeys>
XkbKeys::create(const std::filesystem::path& /*dataDir*/,
                const std::string& /*layout*/,
                bool /*isoFolio*/) {
  return nullptr;
}

std::optional<XkbKeys::Key>
XkbKeys::press(int /*keyCode*/, bool /*repeat*/) {
  return std::nullopt;
}

void
XkbKeys::release(int /*keyCode*/) {}

#endif

XkbKeys::XkbKeys(std::unique_ptr<Impl> impl, std::string layout, bool isoFolio)
  : impl(std::move(impl)), layoutName(std::move(layout)), isoFolio(isoFolio) {}

XkbKeys::~XkbKeys() = default;
