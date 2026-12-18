#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

/// A physical keyboard read with a standard xkb layout (xkeyboard-config's
/// "fr", "de"...), dead keys included: Linux key codes in, characters and
/// special keys out, for Keyboard::sendKeyDown.
class XkbKeys {
public:
  /// What a key press types: a character (Unicode) or one of layout.h's
  /// special keys, and the modifiers held.
  struct Key {
    int code;
    bool shift;
    bool alt;
    bool ctrl;
  };

  /// The layout from the data in `dataDir`, with its Compose file for dead
  /// keys; null if the layout doesn't load. `isoFolio`: the keyboard is an
  /// rM Type Folio with ISO keys (any language but US), whose codes for two
  /// keys are off by one from a PC keyboard's.
  static std::unique_ptr<XkbKeys> create(const std::filesystem::path& dataDir,
                                         const std::string& layout,
                                         bool isoFolio = false);

  ~XkbKeys();
  XkbKeys(const XkbKeys&) = delete;
  XkbKeys& operator=(const XkbKeys&) = delete;

  /// A Linux key code pressed, or repeated as it's held, and released: what
  /// it types, if anything.
  std::optional<Key> press(int keyCode, bool repeat = false);
  void release(int keyCode);

  const std::string& layout() const { return layoutName; }

private:
  struct Impl;
  XkbKeys(std::unique_ptr<Impl> impl, std::string layout, bool isoFolio);

  /// The PC keyboard's code for a key of this keyboard
  int pcKeyCode(int keyCode) const;

  std::unique_ptr<Impl> impl;
  std::string layoutName;
  bool isoFolio;
};

/// The xkb layout for the language a keyboard reports ("FR" -> "fr").
std::string
xkbLayoutForLanguage(std::string_view language);

/// Where the app's xkb data lives: an "xkb" directory next to the
/// executable, if there's one.
std::optional<std::filesystem::path>
findXkbData();
