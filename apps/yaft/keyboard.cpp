#include "keyboard.h"

#include "layout.h"

#include "terminal_adapter.h"

#include <utf8.h>

#include <array>
#include <cctype>
#include <iterator>
#include <linux/input-event-codes.h>
#include <string>
#include <string_view>
#include <utility>

using namespace rmlib;

namespace {

constexpr auto pen_slot = 0x1000;

const std::vector<std::pair<std::string_view, std::string_view>> print_names = {
  { ":backspace", "<==" }, { ":tab", "<=>" }, { ":enter", "\\n" },
  { ":shift", "shift" },   { ":up", "^" },    { ":down", "v" },
  { ":left", "<" },        { ":right", ">" },
};

constexpr bool
isModifier(int scancode) {
  return scancode == Shift || scancode == Ctrl || scancode == Alt;
}

// Maps a SpecialKeys value to libghostty's layout-independent physical key
// identity, used by its key encoder for cursor/function-key sequences.
constexpr GhosttyKey
specialToGhosttyKey(int scancode) {
  switch (scancode) {
    case Escape:
      return GHOSTTY_KEY_ESCAPE;
    case Tab:
      return GHOSTTY_KEY_TAB;
    case Backspace:
      return GHOSTTY_KEY_BACKSPACE;
    case Enter:
      return GHOSTTY_KEY_ENTER;
    case Del:
      return GHOSTTY_KEY_DELETE;
    case Home:
      return GHOSTTY_KEY_HOME;
    case End:
      return GHOSTTY_KEY_END;
    case Left:
      return GHOSTTY_KEY_ARROW_LEFT;
    case Up:
      return GHOSTTY_KEY_ARROW_UP;
    case Right:
      return GHOSTTY_KEY_ARROW_RIGHT;
    case Down:
      return GHOSTTY_KEY_ARROW_DOWN;
    case PageUp:
      return GHOSTTY_KEY_PAGE_UP;
    case PageDown:
      return GHOSTTY_KEY_PAGE_DOWN;
    default:
      return GHOSTTY_KEY_UNIDENTIFIED;
  }
}

template<typename Ev>
int
getSlot(const Ev& ev) {
  return ev.slot;
}

template<>
int
getSlot<input::PenEvent>(const input::PenEvent& ev) {
  return pen_slot;
}
} // namespace

std::unique_ptr<rmlib::RenderObject>
Keyboard::createRenderObject() const {
  return std::make_unique<KeyboardRenderObject>(*this);
}

KeyboardRenderObject::KeyboardRenderObject(const Keyboard& keyboard)
  : LeafRenderObject(keyboard) {
  updateLayout();
  markNeedsRebuild();
}

void
KeyboardRenderObject::update(const Keyboard& keyboard) {
  bool needsReLayout = &keyboard.params.layout != &widget->params.layout;
  widget = &keyboard;

  if (needsReLayout) {
    updateLayout();
    markNeedsLayout();
  }
}

void
KeyboardRenderObject::doRebuild(rmlib::AppContext& ctx,
                                const rmlib::BuildContext& /*buildContext*/) {
  const auto duration = getWidget().params.repeatTime;
  repeatTimer = ctx.addTimer(duration, [this]() { updateRepeat(); }, duration);
}

rmlib::Size
KeyboardRenderObject::doLayout(const rmlib::Constraints& constraints) {
  const auto numRows = widget->params.layout.numRows();
  const auto numCols = widget->params.layout.numCols();

  if (constraints.isBounded() && numRows != 0 && numCols != 0) {
    keyHeight = float(constraints.max.height) / numRows;
    keyWidth = float(constraints.max.width) / numCols;
    return constraints.max;
  }

  if (constraints.hasBoundedHeight() && numRows != 0) {
    keyHeight = float(constraints.max.height) / numRows;
    keyWidth = keyHeight / Keyboard::key_height * Keyboard::key_width;
    return Size{ int(keyWidth * numCols), int(keyHeight * numRows) };
  }

  if (constraints.hasBoundedWidth() && numCols != 0) {
    keyWidth = float(constraints.max.width) / numCols;
    keyHeight = keyWidth / Keyboard::key_width * Keyboard::key_height;
    return Size{ int(keyWidth * numCols), int(keyHeight * numRows) };
  }

  keyHeight = Keyboard::key_height;
  keyWidth = Keyboard::key_width;
  return constraints.min;
}

void
KeyboardRenderObject::doDraw(rmlib::Canvas& canvas,
                             std::vector<rmlib::UpdateRegion>& out) {
  Point pos = { 0, 0 };

  const auto start = out.size();
  for (const auto& row : widget->params.layout.rows) {
    pos.x = 0;

    for (const auto& key : row) {
      auto region = drawKey(pos, key, canvas);
      if (!region.region.empty()) {
        out.push_back(region);
      }

      pos.x += key.width * int(keyWidth);
    }

    pos.y += keyHeight;
  }

  if (!isPartialDraw()) {
    forEachSince(out, start, [](UpdateRegion& region) {
      region.waveform = fb::Waveform::GC16Fast;
    });
  }
}

void
KeyboardRenderObject::doHandleInput(const rmlib::input::Event& ev) {
  std::visit(
    [this](const auto& ev) {
      if constexpr (rmlib::input::is_pointer_event<
                      std::decay_t<decltype(ev)>>) {
        if (getLocalRect().contains(ev.location) || ev.isUp()) {
          handleTouchEvent(ev);
        }
      } else {
        handleKeyEvent(ev);
      }
    },
    ev);
}

void
KeyboardRenderObject::updateRepeat() {
  const auto time = TimeSource::now();
  const auto repeatTime = getWidget().params.repeatTime;

  for (auto& [key, state] : keyState) {
    if (state.slot == -1) {
      continue;
    }

    if (time > state.nextRepeat) {
      // If a modifier is long pressed, stick it.
      if (isModifier(key->code) && !state.held) {
        state.held = true;
        state.dirty = true;
        markNeedsDraw(/* full */ false);
      } else {
        sendKeyDown(*key, /* repeat */ true);
      }

      // Don't continue to repeat keys with special actions on longpress
      if (key->longPressCode == 0) {
        state.nextRepeat += repeatTime;
      } else {
        state.nextRepeat += std::chrono::hours(5);
      }
    }
  }

  for (auto& [key, state] : physKeyState) {
    if (!state.down) {
      continue;
    }

    if (time > state.nextRepeat) {
      // Tap timer expired.
      state.tap = false;

      if (key->holdCode == 0) {
        if (!isModifier(key->scancode)) {
          sendKeyDown(*key, /* repeat */ true);
        }

        state.nextRepeat += repeatTime;
      }
    }
  }
}

void
KeyboardRenderObject::updateLayout() {
  keyState.clear();
  physKeyState.clear();

  altKey = nullptr;
  ctrlKey = nullptr;
  shiftKey = nullptr;

  for (const auto& row : widget->params.layout.rows) {
    for (const auto& key : row) {
      if (key.code == ModifierKeys::Alt) {
        assert(altKey == nullptr);
        altKey = &key;
      } else if (key.code == ModifierKeys::Ctrl) {
        assert(ctrlKey == nullptr);
        ctrlKey = &key;
      } else if (key.code == ModifierKeys::Shift) {
        assert(shiftKey == nullptr);
        shiftKey = &key;
      }
    }
  }
}

void
KeyboardRenderObject::sendKeyDown(int scancode,
                                  bool shift,
                                  bool alt,
                                  bool ctrl,
                                  bool repeat) {
  if (isCallback(scancode)) {
    if (widget->callback) {
      widget->callback(getCallback(scancode));
    }
    return;
  }

  GhosttyMods mods = 0;
  if (shift) {
    mods |= GHOSTTY_MODS_SHIFT;
  }
  if (ctrl) {
    mods |= GHOSTTY_MODS_CTRL;
  }
  if (alt) {
    mods |= GHOSTTY_MODS_ALT;
  }
  const auto action =
    repeat ? GHOSTTY_KEY_ACTION_REPEAT : GHOSTTY_KEY_ACTION_PRESS;

  if (scancode >= Escape) {
    const auto key = specialToGhosttyKey(scancode);
    if (key == GHOSTTY_KEY_UNIDENTIFIED) {
      std::cerr << "unknown special key: " << scancode << std::endl;
      return;
    }
    widget->term->sendKey(action, key, mods);
    return;
  }

  if (scancode < 0x20 || isprint(scancode) != 0) {
    char c = char(scancode);
    if (isalpha(scancode) != 0 && !shift) {
      c = char(tolower(scancode));
    }
    widget->term->sendKey(action,
                          GHOSTTY_KEY_UNIDENTIFIED,
                          mods,
                          std::string_view(&c, 1),
                          uint32_t(uint8_t(scancode)));
    return;
  }

  // Beyond ASCII (é, ç, €...): the character itself, as UTF-8
  if (scancode >= 0xA0 && scancode < 0x110000) {
    std::string utf8;
    utf8::append(char32_t(scancode), std::back_inserter(utf8));
    widget->term->sendKey(
      action, GHOSTTY_KEY_UNIDENTIFIED, mods, utf8, uint32_t(scancode));
    return;
  }

  std::cerr << "unknown key combo: " << scancode << " shift " << shift
            << " ctrl " << ctrl << " alt " << alt << std::endl;
}

void
KeyboardRenderObject::sendKeyDown(const KeyInfo& key, bool repeat) {
  if (isModifier(key.code)) {
    return;
  }

  // Lookup modifier state.
  bool shift = shiftKey == nullptr ? false : keyState[shiftKey].isDown();
  bool alt = altKey == nullptr ? false : keyState[altKey].isDown();
  bool ctrl = ctrlKey == nullptr ? false : keyState[ctrlKey].isDown();

  // scancode, use alt code if shift is pressed.
  auto scancode = (key.altCode != 0 && shift) ? key.altCode : key.code;
  if (repeat && key.longPressCode != 0) {
    scancode = key.longPressCode;
  }
  sendKeyDown(scancode, shift, alt, ctrl, repeat);
}

void
KeyboardRenderObject::sendKeyDown(const EvKeyInfo& key, bool repeat) {
  if (isModifier(key.scancode)) {
    return;
  }

  const auto anyKeyDown = [this, &key](int scancode) {
    return std::any_of(
      physKeyState.begin(),
      physKeyState.end(),
      [&key, scancode](auto& codeAndKey) {
        // is the main scancode a modifier that's held.
        if (codeAndKey.first->scancode == scancode && codeAndKey.second.down) {
          return true;
        }

        // Or a tap hold key that's down and not within the tap
        // delay.
        if (codeAndKey.first != &key &&
            codeAndKey.first->holdCode == scancode &&
            codeAndKey.second.down /*&& !codeAndKey.second.tap*/) {
          return true;
        }

        return false;
      });
  };

  bool shift = anyKeyDown(Shift);
  bool alt = anyKeyDown(Alt);
  bool ctrl = anyKeyDown(Ctrl);
  bool mod1 = anyKeyDown(Mod1);
  bool mod2 = anyKeyDown(Mod2);

  auto scancode = [&] {
    if (key.mod1Scancode != 0 && mod1) {
      return key.mod1Scancode;
    }
    if (key.mod2Scancode != 0 && mod2) {
      return key.mod2Scancode;
    }
    if (key.shfitScancode != 0 && shift) {
      return key.shfitScancode;
    }

    return key.scancode;
  }();

  sendKeyDown(scancode, shift, alt, ctrl, repeat);
}

const KeyInfo*
KeyboardRenderObject::getKey(const rmlib::Point& point) {
  if (!getLocalRect().contains(point)) {
    return nullptr;
  }

  const auto rowIdx = int(point.y / keyHeight);
  const auto columnIdx = int(point.x / keyWidth);
  const auto& row = widget->params.layout.rows[rowIdx];

  int keyCounter = 0;
  for (const auto& key : row) {
    if (keyCounter <= columnIdx && columnIdx < keyCounter + key.width) {
      return &key;
    }
    keyCounter += key.width;
  }
  return nullptr;
}

void
KeyboardRenderObject::clearSticky() {
  for (const auto* key : { shiftKey, altKey, ctrlKey }) {
    if (key == nullptr) {
      continue;
    }

    auto& state = keyState[key];

    // Prevent key being held when multi touch typing.
    state.nextRepeat = TimeSource::now() + getWidget().params.repeatDelay;

    if (state.stuck) {
      state.stuck = false;
      state.dirty = true;
    }
  }
}

template<typename Ev>
void
KeyboardRenderObject::handleTouchEvent(const Ev& ev) {
  if (ev.isDown()) {
    auto* key = getKey(ev.location);
    if (key == nullptr) {
      return;
    }

    sendKeyDown(*key);

    auto& state = keyState[key];
    state.dirty = true;
    state.slot = getSlot(ev);
    state.nextRepeat = TimeSource::now() + getWidget().params.repeatDelay;

    if (isModifier(key->code)) {
      if (!state.held) {
        state.stuck = !state.stuck;
      }
      state.held = false;
    } else {
      clearSticky();
    }

    markNeedsDraw(/* full */ false);
  } else if (ev.isUp()) {
    auto keyIt = std::find_if(
      keyState.begin(), keyState.end(), [slot = getSlot(ev)](const auto& pair) {
        return pair.second.slot == slot;
      });
    if (keyIt == keyState.end()) {
      return;
    }

    keyIt->second.dirty = true;
    keyIt->second.slot = -1;
    markNeedsDraw(/* full */ false);
  }
}

namespace {
// The Qt::Key values AppLoad forwards
namespace qtkey {
constexpr int escape = 0x01000000;
constexpr int tab = 0x01000001;
constexpr int backtab = 0x01000002;
constexpr int backspace = 0x01000003;
constexpr int enter = 0x01000004;
constexpr int keypad_enter = 0x01000005;
constexpr int del = 0x01000007;
constexpr int home = 0x01000010;
constexpr int end = 0x01000011;
constexpr int left = 0x01000012;
constexpr int up = 0x01000013;
constexpr int right = 0x01000014;
constexpr int down = 0x01000015;
constexpr int page_up = 0x01000016;
constexpr int page_down = 0x01000017;
constexpr int shift = 0x01000020;
constexpr int control = 0x01000021;
constexpr int alt = 0x01000023;
constexpr int caps_lock = 0x01000024;
constexpr int alt_gr = 0x01001103;
constexpr int dead_grave = 0x01001250;
constexpr int dead_acute = 0x01001251;
constexpr int dead_circumflex = 0x01001252;
constexpr int dead_tilde = 0x01001253;
constexpr int dead_diaeresis = 0x01001257;
} // namespace qtkey

int
specialFromQtKey(int key) {
  switch (key) {
    case qtkey::escape:
      return Escape;
    case qtkey::tab:
    case qtkey::backtab:
      return Tab;
    case qtkey::backspace:
      return Backspace;
    case qtkey::enter:
    case qtkey::keypad_enter:
      return Enter;
    case qtkey::del:
      return Del;
    case qtkey::home:
      return Home;
    case qtkey::end:
      return End;
    case qtkey::left:
      return Left;
    case qtkey::up:
      return Up;
    case qtkey::right:
      return Right;
    case qtkey::down:
      return Down;
    case qtkey::page_up:
      return PageUp;
    case qtkey::page_down:
      return PageDown;
    default:
      return 0;
  }
}

int
accentOfDeadKey(int key) {
  switch (key) {
    case qtkey::dead_grave:
      return '`';
    case qtkey::dead_acute:
      return 0xB4; // ´
    case qtkey::dead_circumflex:
      return '^';
    case qtkey::dead_tilde:
      return '~';
    case qtkey::dead_diaeresis:
      return 0xA8; // ¨
    default:
      return 0;
  }
}

// Qt keys name letters by their capital: Key_A, Key_Eacute (É)...
bool
isCapitalLetter(int c) {
  return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7);
}

// An accent on a letter, as a dead key then a letter make it: ^ e -> ê.
int
compose(int accent, int c) {
  struct Entry {
    int accent;
    std::string_view from;
    std::u32string_view to;
  };
  static const std::array<Entry, 5> table = { {
    { '^', "aeiouAEIOU", U"âêîôûÂÊÎÔÛ" },
    { 0xA8, "aeiouyAEIOUY", U"äëïöüÿÄËÏÖÜŸ" },
    { '`', "aeiouAEIOU", U"àèìòùÀÈÌÒÙ" },
    { 0xB4, "aeiouyAEIOUY", U"áéíóúýÁÉÍÓÚÝ" },
    { '~', "anoANO", U"ãñõÃÑÕ" },
  } };
  for (const auto& entry : table) {
    if (entry.accent != accent) {
      continue;
    }
    const auto pos = entry.from.find(char(c));
    if (c < 0x80 && pos != std::string_view::npos) {
      return int(entry.to[pos]);
    }
  }
  return 0;
}
} // namespace

void
KeyboardRenderObject::handleHostKeyEvent(const rmlib::input::KeyEvent& ev) {
  auto& state = hostKeys;
  const bool press = ev.type != input::KeyEvent::Release;
  const int key = ev.keyCode;
  // A release without its press: the input method took the press, to
  // compose an accent ("^" then "e"), and never passes the result on.
  bool swallowed = false;
  if (press) {
    state.pressed.insert(key);
  } else {
    swallowed = state.pressed.erase(key) == 0;
  }

  switch (key) {
    case qtkey::shift:
      state.shift = press;
      return;
    case qtkey::control: // Ctrl comes from the keyboard's device instead
      return;
    case qtkey::alt:
      state.alt = press;
      return;
    case qtkey::alt_gr:
      state.altGr = press;
      return;
    case qtkey::caps_lock:
      if (press) {
        state.capsLock = !state.capsLock;
      }
      return;
    default:
      break;
  }
  if (!press && !swallowed) {
    return;
  }

  if (const auto accent = accentOfDeadKey(key); accent != 0) {
    state.deadKey = accent;
    return;
  }
  // Keys taken by the input method count when they finish an accent
  if (swallowed && state.deadKey == 0) {
    return;
  }

  if (const auto special = specialFromQtKey(key); special != 0) {
    state.deadKey = 0;
    sendKeyDown(
      special, state.shift || key == qtkey::backtab, state.alt, state.ctrl);
    return;
  }

  if (key >= Escape) { // other keys without a character: volume, power...
    return;
  }

  // A character, already the one the layout gives (Shift and AltGr
  // included): only letters still need their case.
  int c = key;
  const bool capital = state.shift != state.capsLock;
  // Qt has no key for the euro sign: AppLoad sends AltGr+E as an E, its
  // text left out. AltGr+E is the euro sign on every European layout.
  if (state.altGr && c == 'E') {
    c = 0x20AC;
  }
  if (isCapitalLetter(c) && !capital) {
    c = c < 0x80 ? std::tolower(c) : c + 0x20;
  }

  if (state.deadKey != 0) {
    const auto accent = std::exchange(state.deadKey, 0);
    if (c == ' ') {
      c = accent;
    } else if (const auto composed = compose(accent, c); composed != 0) {
      c = composed;
    } else {
      sendKeyDown(accent, false, false, false);
    }
  }

  // ASCII letters go as capitals with the shift flag, for Ctrl and Alt
  // combinations; the rest as the character itself.
  if (c < 0x80 && std::isalpha(c) != 0) {
    sendKeyDown(std::toupper(c), capital, state.alt, state.ctrl);
  } else {
    sendKeyDown(c, false, state.alt, state.ctrl);
  }
}

void
KeyboardRenderObject::handleKeyEvent(const rmlib::input::KeyEvent& ev) {
  if (ev.source == input::KeyEvent::Host) {
    if (widget->params.hostKeys) {
      handleHostKeyEvent(ev);
    }
    return;
  }
  if (widget->params.hostKeys) {
    // The same keys come from AppLoad, but for Ctrl's press, which xochitl
    // keeps: Ctrl is at the same place on every layout, so read it here.
    if (ev.keyCode == KEY_LEFTCTRL || ev.keyCode == KEY_RIGHTCTRL) {
      hostKeys.ctrl = ev.type != input::KeyEvent::Release;
    }
    return;
  }

  const auto& keymap = widget->params.keymap;

  auto it = keymap.find(ev.keyCode);
  if (it == keymap.end()) {
    std::cerr << "Unknown physical key: " << ev.keyCode << "\n";
    return;
  }
  const auto& key = it->second;
  auto& state = physKeyState[&key];

  const bool isTapHold = key.holdCode != 0;

  if (ev.type == input::KeyEvent::Press) {
    state.down = true;
    state.tap = true;

    // TODO: make configurable.
    const auto delay = isTapHold ? std::chrono::milliseconds(200)
                                 : getWidget().params.repeatDelay;
    state.nextRepeat = TimeSource::now() + delay;

    // Tap hold keys only trigger after tap delay.
    if (!isTapHold) {
      sendKeyDown(key);
    }
  } else if (ev.type == input::KeyEvent::Release) {
    if (isTapHold && state.tap) {
      sendKeyDown(key);
    }

    state.down = false;
  }
}

rmlib::UpdateRegion
KeyboardRenderObject::drawKey(rmlib::Point pos,
                              const KeyInfo& key,
                              rmlib::Canvas& canvas) {
  auto& state = keyState[&key];
  if (isPartialDraw() && !state.dirty) {
    return {};
  }

  const auto keyWidth = int(this->keyWidth) * key.width;
  const auto keyHeight = int(this->keyHeight);
  const auto keyRect =
    Rect{ .topLeft = pos,
          .bottomRight = pos + Point{ keyWidth - 1, keyHeight - 1 } };

  canvas.set(keyRect, white);
  canvas.drawLine(pos, pos + Point{ keyWidth - 1, 0 }, black);
  canvas.drawLine(pos, pos + Point{ 0, keyHeight - 1 }, black);

  const auto printName = [&key] {
    if (key.name[0] != ':' || key.name.size() == 1) {
      return key.name;
    }

    const auto it =
      std::find_if(print_names.begin(),
                   print_names.end(),
                   [&key](const auto& pair) { return pair.first == key.name; });

    if (it == print_names.end()) {
      return std::string_view("?");
    }
    return it->second;
  }();

  const auto textSize = Canvas::getTextSize(printName, 32);
  canvas.drawText(
    printName,
    { keyRect.topLeft.x + (keyWidth / 2) - (textSize.width / 2),
      keyRect.topLeft.y + (keyHeight / 2) - (textSize.height / 2) },
    32);

  if (!key.altName.empty()) {
    const auto altTextSize = Canvas::getTextSize(key.altName, 26);
    canvas.drawText(key.altName,
                    { keyRect.topLeft.x + keyWidth - altTextSize.width - 4,
                      keyRect.topLeft.y + 3 },
                    26);
  }

  if (state.isDown()) {
    const auto a = keyRect.topLeft + Point{ 2, 2 };
    const auto b = keyRect.bottomRight - Point{ 1, 1 };
    canvas.drawLine(a, { a.x, b.y }, 0x0);
    canvas.drawLine(b, { b.x, a.y }, 0x0);

    if (state.held) {
      canvas.drawLine(a, { b.x, a.y }, 0x0);
      canvas.drawLine(b, { a.x, b.y }, 0x0);
    }
  }

  state.dirty = false;
  return { keyRect, fb::Waveform::DU, fb::UpdateFlags::FastDraw };
}
