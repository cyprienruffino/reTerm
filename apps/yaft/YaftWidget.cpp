#include "YaftWidget.h"

#include "conf.h"
#include "terminal_adapter.h"
#include "util.h"

#include <Device.h>

#include <csignal>
#include <cstring>

#include <cerrno>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <unistdpp/file.h>

using namespace rmlib;

namespace {
const char* termName = "xterm-256color";

// Children's ends reach the event loop through a pipe: the shell's ends
// reTerm, remarkable-wayland-appload's gives the window back
int sigPipe[2] = { -1, -1 };

void
sigHandler(int signo) {
  if (signo == SIGCHLD) {
    int saved = errno;
    char byte = 0;
    (void)!write(sigPipe[1], &byte, 1);
    errno = saved;
  }
}

void
initSignalHandler() {
  if (pipe2(sigPipe, O_CLOEXEC | O_NONBLOCK) != 0) {
    perror("pipe2");
    std::exit(EXIT_FAILURE);
  }

  struct sigaction sigact{};
  memset(&sigact, 0, sizeof(struct sigaction));
  sigact.sa_handler = sigHandler;
  sigact.sa_flags = SA_RESTART;
  sigaction(SIGCHLD, &sigact, nullptr);
}

pid_t
forkAndExec(int* master,
            const char* cmd,
            char* const argv[],
            int lines,
            int cols) {
  pid_t pid = 0;
  struct winsize ws{};
  ws.ws_row = lines;
  ws.ws_col = cols;
  /* XXX: this variables are UNUSED (man tty_ioctl),
          but useful for calculating terminal cell size */
  ws.ws_ypixel = CELL_HEIGHT * lines;
  ws.ws_xpixel = CELL_WIDTH * cols;

  pid = eforkpty(master, nullptr, &ws);
  if (pid < 0) {
    return -1;
  }
  if (pid == 0) { /* child */
    setenv("TERM", termName, 1);
    execvp(cmd, argv);
    /* never reach here */
    exit(EXIT_FAILURE);
  }
  return pid;
}

// Wayland apps started in the shell find remarkable-wayland-appload's socket, and
// use Wayland, drawing without OpenGL. AppLoad passes xochitl's Qt
// settings on: they're not for these apps.
void
setWaylandEnv(const std::string& display) {
  setenv("WAYLAND_DISPLAY", display.c_str(), 1);
  if (const char* qpa = getenv("QT_QPA_PLATFORM");
      qpa == nullptr || strcmp(qpa, "epaper") == 0) {
    setenv("QT_QPA_PLATFORM", "wayland", 1);
  }
  for (const char* im : { "QT_IM_MODULES", "QT_IM_MODULE" }) {
    if (const char* value = getenv(im);
        value != nullptr && strcmp(value, "xochitl") == 0) {
      unsetenv(im);
    }
  }
  setenv("GDK_BACKEND", "wayland", 0);
  setenv("GSK_RENDERER", "cairo", 0);
  setenv("SDL_VIDEODRIVER", "wayland", 0);
  setenv("MOZ_ENABLE_WAYLAND", "1", 0);
  setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
}

// Clients need a runtime directory, which AppLoad's environment lacks
std::string
runtimeDir() {
  struct stat st{};
  if (const char* dir = getenv("XDG_RUNTIME_DIR");
      dir != nullptr && stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) {
    return dir;
  }
  std::string dir = "/run/user/" + std::to_string(getuid());
  if (stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
    dir = "/tmp/reterm-" + std::to_string(getuid());
    mkdir(dir.c_str(), 0700);
  }
  setenv("XDG_RUNTIME_DIR", dir.c_str(), 1);
  return dir;
}
} // namespace

YaftConfigAndError
Yaft::getConfigAndError() const {
  if (std::holds_alternative<YaftConfigAndError>(configOrPath)) {
    return std::get<YaftConfigAndError>(configOrPath);
  }

  return loadConfigOrMakeDefault(std::get<std::filesystem::path>(configOrPath));
}

YaftState::~YaftState() {
  signal(SIGCHLD, SIG_DFL);
  if (!waylandPath.empty()) {
    unlink(waylandPath.c_str());
  }
}

void
YaftState::logTerm(std::string_view str) {
  term->parse(reinterpret_cast<const uint8_t*>(str.data()), str.size());
}

void
YaftState::init(rmlib::AppContext& ctx, const rmlib::BuildContext& /*unused*/) {
  // Terminal needs the maximum size to seed the initial pty size; doLayout()
  // resizes it to the real size once known.
  int maxSize = std::max(ctx.getFbCanvas().width(), ctx.getFbCanvas().height());
  term = std::make_unique<Terminal>(maxSize, maxSize);

  auto cfgAndError = getWidget().getConfigAndError();
  config = std::move(cfgAndError.config);

  if (const auto& err = cfgAndError.err; err.has_value()) {
    logTerm(err->msg);
  }

  if (std::holds_alternative<std::filesystem::path>(getWidget().configOrPath)) {
    watchPath = std::get<std::filesystem::path>(getWidget().configOrPath);
    inotifyFd = unistdpp::FD(inotify_init1(IN_CLOEXEC));
    if (inotifyFd.isValid()) {
      inotifyWd = inotify_add_watch(inotifyFd.fd,
                                    watchPath.parent_path().c_str(),
                                    IN_MODIFY | IN_CREATE | IN_CLOSE_WRITE);

      inotifyFdHandle =
        ctx.listenFd(inotifyFd.fd, [this, &ctx] { readInotify(ctx); });
    }
  }

  initSignalHandler();
  sigFdHandle = ctx.listenFd(sigPipe[0], [this, &ctx] { reapChildren(ctx); });

  // Before the shell starts: it gets the Wayland environment
  if (!config.wayland.empty()) {
    setupWayland(ctx);
  }

  shellPid = forkAndExec(&term->fd,
                         getWidget().cmd,
                         getWidget().argv,
                         term->lines,
                         term->cols);
  if (shellPid < 0) {
    puts("Failed to fork!");
    std::exit(EXIT_FAILURE);
  }

  termFdHandle = ctx.listenFd(term->fd, [this] {
    std::array<char, 512> buf{};
    auto size = read(term->fd, buf.data(), buf.size());

    // Only update if the buffer isn't full. Otherwise more data is comming
    // probably.
    if (size != int(buf.size())) {
      setState([&](auto& self) {
        self.term->parse(reinterpret_cast<uint8_t*>(buf.data()), size);
      });
    } else {
      term->parse(reinterpret_cast<uint8_t*>(buf.data()), size);
    }
  });

  // listen to stdin in debug.
  if constexpr (USE_STDIN != 0U) {
    stdinFdHandle = ctx.listenFd(STDIN_FILENO, [this] {
      std::array<char, 512> buf{};
      auto size = read(STDIN_FILENO, buf.data(), buf.size());
      if (size > 0) {
        term->write(reinterpret_cast<const uint8_t*>(buf.data()), size);
      }
    });
  }

  checkLandscape(ctx);
  ctx.onDeviceUpdate([this, &ctx] { modify().checkLandscape(ctx); });
}

void
YaftState::reapChildren(rmlib::AppContext& ctx) {
  char buf[64];
  while (read(sigPipe[0], buf, sizeof(buf)) > 0) {
  }
  int status = 0;
  pid_t pid = 0;
  while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    if (pid == shellPid) {
      ctx.stop();
    } else if (pid == compositorPid) {
      compositorPid = -1;
      if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        logTerm("reterm: remarkable-wayland-appload failed\r\n");
      }
      // Clients it left waiting can't be served: turned away, or the next
      // compositor would start for nothing
      int client = 0;
      while ((client = accept4(waylandSocket.fd, nullptr, nullptr,
                               SOCK_NONBLOCK | SOCK_CLOEXEC)) >= 0) {
        close(client);
      }
      ctx.resume();
      listenWayland(ctx);
    }
  }
}

// GUI apps started in the shell connect to this socket. The first one
// starts remarkable-wayland-appload on it, in reTerm's window (AppLoad lets several
// programs share one): reTerm hands it over, neither drawing nor reading
// input, until the last app is gone and the compositor exits.
void
YaftState::setupWayland(rmlib::AppContext& ctx) {
  const auto dir = runtimeDir();
  const auto name = "wayland-reterm-" + std::to_string(getpid());
  waylandPath = dir + "/" + name;
  unlink(waylandPath.c_str());

  waylandSocket =
    unistdpp::FD(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (!waylandSocket.isValid() || waylandPath.size() >= sizeof(addr.sun_path)) {
    logTerm("reterm: no Wayland socket\r\n");
    waylandPath.clear();
    return;
  }
  strncpy(addr.sun_path, waylandPath.c_str(), sizeof(addr.sun_path) - 1);
  if (bind(waylandSocket.fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
      listen(waylandSocket.fd, 16) != 0) {
    logTerm("reterm: no Wayland socket: " + std::string(strerror(errno)) + "\r\n");
    waylandSocket = unistdpp::FD();
    waylandPath.clear();
    return;
  }
  setWaylandEnv(name);
  listenWayland(ctx);
}

void
YaftState::listenWayland(rmlib::AppContext& ctx) {
  waylandFdHandle =
    ctx.listenFd(waylandSocket.fd, [this, &ctx] { startCompositor(ctx); });
}

void
YaftState::startCompositor(rmlib::AppContext& ctx) {
  // The compositor accepts the clients from now on
  waylandFdHandle.disable();

  const auto fd = std::to_string(waylandSocket.fd);
  const pid_t pid = fork();
  if (pid == 0) {
    // It keeps the socket (and AppLoad's QTFB_KEY, from the environment)
    fcntl(waylandSocket.fd, F_SETFD, 0);
    signal(SIGCHLD, SIG_DFL);
    execl(config.wayland.c_str(), config.wayland.c_str(), "-L", fd.c_str(), nullptr);
    _exit(127);
  }
  if (pid < 0) {
    logTerm("reterm: can't start remarkable-wayland-appload\r\n");
    listenWayland(ctx);
    return;
  }
  compositorPid = pid;
  ctx.suspend();
}

void
YaftState::checkLandscape(rmlib::AppContext& ctx) {
  keymap = config.keymap;
  if (keymap == nullptr) { // "auto"
    keymap = &rm_qwerty_keymap;
    updateXkb(ctx);
  } else {
    xkb.reset();
  }

  // Under AppLoad, follow the screen: xochitl turns with the tablet and the
  // Type Folio, and AppLoad passes it on.
  if (const auto hostRotation = ctx.getInputManager().getHostRotation()) {
    hideKeyboard =
      config.autoRotate &&
      ctx.getInputManager().getBaseDevices().pogoKeyboard != nullptr &&
      *hostRotation != Rotation::None && *hostRotation != Rotation::Inverted;
    rotation = *hostRotation;
    return;
  }
  if (config.autoRotate) {
    const auto hasKeyboard =
      ctx.getInputManager().getBaseDevices().pogoKeyboard != nullptr;
    hideKeyboard = hasKeyboard;
    rotation = hasKeyboard ? Rotation::Clockwise : config.rotation;
  } else {
    rotation = config.rotation;
  }
}

void
YaftState::updateXkb(rmlib::AppContext& ctx) {
  // The standard layout for the language the keyboard reports, from the xkb
  // data shipped with the app; without it, the rM keyboard's US keymap.
  const auto* keyboard = ctx.getInputManager().getBaseDevices().pogoKeyboard;
  const auto language = keyboard != nullptr
                          ? device::getKeyboardLanguage(keyboard->path)
                          : std::nullopt;
  const auto layout = xkbLayoutForLanguage(language.value_or("US"));
  if (xkb != nullptr && xkb->layout() == layout) {
    return;
  }

  const auto data = findXkbData();
  if (!data.has_value()) {
    xkb.reset();
    return;
  }
  const bool isoFolio = language.has_value() && *language != "US";
  xkb = XkbKeys::create(*data, layout, isoFolio);
  if (xkb == nullptr) {
    xkb = XkbKeys::create(*data, "us", isoFolio);
  }
}

void
YaftState::readInotify(rmlib::AppContext& ctx) const {
  union {
    std::array<char, 4096> buf;
    inotify_event ev;
  } evUnion;

  auto read = unistdpp::read(inotifyFd, &evUnion, sizeof(evUnion));
  if (!read.has_value()) {
    std::cerr << "inotify read failed: " << to_string(read.error()) << "\n";
    return;
  }

  bool shouldReload = false;
  const inotify_event* event;
  for (char* ptr = evUnion.buf.begin(); ptr < evUnion.buf.begin() + *read;
       ptr += sizeof(struct inotify_event) + event->len) {
    event = (const struct inotify_event*)ptr;

    if (event->wd == inotifyWd && event->name == watchPath.filename()) {
      shouldReload = true;
    }
  }

  if (!shouldReload) {
    return;
  }

  std::cerr << "inotify: Config updated, reloading\n";
  setState([&](auto& self) {
    auto cfgAndErr = loadConfig(self.watchPath);
    if (cfgAndErr.err.has_value()) {
      self.logTerm(cfgAndErr.err->msg);
    }

    self.config = cfgAndErr.config;
    self.checkLandscape(ctx);
  });
}

YaftState
Yaft::createState() {
  return {};
}
