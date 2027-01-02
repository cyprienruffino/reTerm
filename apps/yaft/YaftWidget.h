#pragma once

#include "config.h"
#include "keyboard.h"
#include "layout.h"
#include "screen.h"
#include "terminal_adapter.h"

#include <UI/Rotate.h>
#include <UI/StatefulWidget.h>

#include <filesystem>

class YaftState;

class Yaft : public rmlib::StatefulWidget<Yaft> {
public:
  Yaft(const char* cmd, char* const argv[], YaftConfigAndError config)
    : configOrPath(std::move(config)), cmd(cmd), argv(argv) {}

  Yaft(const char* cmd, char* const argv[], std::filesystem::path configPath)
    : configOrPath(std::move(configPath)), cmd(cmd), argv(argv) {}

  static YaftState createState();

  YaftConfigAndError getConfigAndError() const;

private:
  friend class YaftState;

  std::variant<YaftConfigAndError, std::filesystem::path> configOrPath;

  const char* cmd;
  char* const* argv;
};

class YaftState : public rmlib::StateBase<Yaft> {
public:
  ~YaftState();

  /// Logs the given string to the terminal console.
  void logTerm(std::string_view str);

  void init(rmlib::AppContext& ctx, const rmlib::BuildContext& /*unused*/);

  auto build(rmlib::AppContext& ctx,
             const rmlib::BuildContext& buildCtx) const {
    using namespace rmlib;

    const auto& layout = [this]() -> const Layout& {
      if (hideKeyboard) {
        return empty_layout;
      }

      if (smallKeyboard) {
        return hidden_layout;
      }

      return *config.layout;
    }();

    const auto repeatRateMs =
      std::chrono::milliseconds(1000) / config.repeatRate;
    return Rotated(
      rotation,
      Column(
        Expanded(Screen(term.get(), false, config.autoRefresh)),
        Keyboard(term.get(),
                 KeyboardParams{
                   .layout = layout,
                   .keymap = *keymap,
                   .repeatDelay = std::chrono::milliseconds(config.repeatDelay),
                   .repeatTime = repeatRateMs,
                   .xkb = xkb.get(),
                 },
                 [this](int num) {
                   setState([](auto& self) {
                     self.smallKeyboard = !self.smallKeyboard;
                   });
                 })));
  }

private:
  void checkLandscape(rmlib::AppContext& ctx);
  void updateXkb(rmlib::AppContext& ctx);
  void readInotify(rmlib::AppContext& ctx) const;
  void reapChildren(rmlib::AppContext& ctx);
  void setupWayland(rmlib::AppContext& ctx);
  void listenWayland(rmlib::AppContext& ctx);
  void startCompositor(rmlib::AppContext& ctx);

  std::unique_ptr<Terminal> term;
  rmlib::TimerHandle pogoTimer;

  std::filesystem::path watchPath;
  unistdpp::FD inotifyFd;
  int inotifyWd;

  rmlib::FdHandle inotifyFdHandle;
  rmlib::FdHandle termFdHandle;
  rmlib::FdHandle stdinFdHandle;
  rmlib::FdHandle sigFdHandle;

  pid_t shellPid = -1;
  // remarkable-wayland-appload, while GUI apps have the window
  pid_t compositorPid = -1;
  unistdpp::FD waylandSocket;
  std::string waylandPath;
  rmlib::FdHandle waylandFdHandle;

  YaftConfig config;
  rmlib::Rotation rotation = rmlib::Rotation::None;
  bool smallKeyboard = false;
  bool hideKeyboard = false;
  const KeyMap* keymap = &rm_qwerty_keymap; // config.keymap, or rm-qwerty
  // With keymap "auto", physical keyboards in their language's xkb layout
  std::unique_ptr<XkbKeys> xkb;
};
