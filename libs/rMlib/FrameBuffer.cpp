#include "FrameBuffer.h"
#include "Device.h"
#include "Qtfb.h"
#include "UI/Util.h"

#include <unistdpp/file.h>
#include <unistdpp/ioctl.h>

#include <array>
#include <cassert>
#include <climits>
#include <iostream>
#include <vector>

#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// 'linux'
#include "mxcfb.h"
#include "rm2.h"

namespace rmlib::fb {

static_assert(static_cast<int>(UpdateFlags::None) == RM2_FLAG_NONE);
static_assert(static_cast<int>(UpdateFlags::Sync) == RM2_FLAG_SYNC);
static_assert(static_cast<int>(UpdateFlags::FastDraw) == RM2_FLAG_FAST_DRAW);

namespace {
constexpr auto fb_path = "/dev/fb0";

mxcfb_update_data
makeUpdateData(FrameBuffer::Type type,
               Rect region,
               Waveform waveform,
               UpdateFlags flags) {
  auto update = mxcfb_update_data{};

  update.update_region.left = region.topLeft.x;
  update.update_region.top = region.topLeft.y;
  update.update_region.width = region.width();
  update.update_region.height = region.height();

  update.waveform_mode = [&] {
    switch (waveform) {
      case Waveform::DU:
        return WAVEFORM_MODE_DU;
      case Waveform::A2:
        return WAVEFORM_MODE_A2;
      default:
      case Waveform::GC16:
        return WAVEFORM_MODE_GC16;
      case Waveform::GC16Fast:
        return WAVEFORM_MODE_GL16;
    }
  }();

  if (type == FrameBuffer::rM2Stuff) {
    update.update_mode = RM2_UPDATE_MODE;
    update.flags = static_cast<int>(flags);
  } else {
    update.update_mode =
      (flags & UpdateFlags::Sync) != 0 ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL;

    constexpr auto temp_use_remarkable_draw = 0x0018;
    constexpr auto epdc_flag_exp1 = 0x270ce20;

    update.update_marker = 0;
    update.dither_mode = epdc_flag_exp1;
    update.temp = temp_use_remarkable_draw;
    update.flags = 0;
  }

  return update;
}

// Debug logging.
void
logUpdate(Waveform waveform, const mxcfb_update_data& update) {
  assert([&] {
    const auto waveformStr = [waveform] {
      switch (waveform) {
        case Waveform::DU:
          return "DU";
        case Waveform::GC16:
          return "GC16";
        case Waveform::GC16Fast:
          return "GC16Fast";
        default:
          return "???";
      }
    }();
    std::cerr << "UPDATE " << waveformStr << " region: {"
              << update.update_region.left << " "
              << " " << update.update_region.top << " "
              << update.update_region.width << " "
              << update.update_region.height << "}\n";
    return true;
  }());
}
} // namespace

ErrorOr<FrameBuffer::Type>
FrameBuffer::detectType() {
  auto devType = TRY(device::getDeviceType());
  switch (devType) {
    case device::DeviceType::paperPro:
    case device::DeviceType::paperProMove:
      if (qtfb::isQtfbApp()) {
        return Qtfb;
      }
      return Error::make("Start this app from AppLoad (qtfb)");
    default:
    case device::DeviceType::reMarkable1:
      std::cerr << "rM1 currently untested, please open a github issue if "
                   "you encounter any issues\n";

      return rM1;
    case device::DeviceType::reMarkable2:
      if (getenv("RM2STUFF_RM2FB") != nullptr) {
        std::cerr << "Using our own rm2fb!\n";
        return rM2Stuff;
      }

      if (getenv("RM2FB_SHIM") != nullptr) {
        std::cerr << "Using rm2fb shim\n";
        return Shim;
      }

      // check if shared mem exists
      assert(false);
      return Error::make("Unsupported device, please install rm2fb");
  }
}

ErrorOr<FrameBuffer>
FrameBuffer::open(std::optional<Size> requestedSize) {
  const auto fbType = TRY(detectType());
  if (fbType == Qtfb) {
    return openQtfb();
  }

  auto fd = TRY(unistdpp::open(fb_path, O_RDWR));

  fb_var_screeninfo screeninfo{};
  TRY(
    unistdpp::ioctl<fb_var_screeninfo*>(fd, FBIOGET_VSCREENINFO, &screeninfo));
  fb_fix_screeninfo fixScreenInfo{};
  TRY(unistdpp::ioctl<fb_fix_screeninfo*>(
    fd, FBIOGET_FSCREENINFO, &fixScreenInfo));
  // TODO: SET_VSCREENINFO with requested size...

  auto components = int(screeninfo.bits_per_pixel / CHAR_BIT);
  auto width = int(screeninfo.xres);
  auto height = int(screeninfo.yres);
  auto stride = int(fixScreenInfo.line_length);

  auto* memory = static_cast<uint8_t*>(mmap(
    nullptr, stride * height, PROT_READ | PROT_WRITE, MAP_SHARED, fd.fd, 0));

  if (memory == nullptr) {
    return Error::make("Error mapping fb");
  }

  Canvas canvas(memory, width, height, stride, components);
  return FrameBuffer(fbType, std::move(fd), canvas);
}

ErrorOr<FrameBuffer>
FrameBuffer::openQtfb() {
  using namespace qtfb::proto;

  const auto devType = TRY(device::getDeviceType());
  const auto size = device::getScreenSize(devType);
  const uint8_t format = devType == device::DeviceType::paperProMove
                           ? fmt_rmppm_rgb565
                           : fmt_rmpp_rgb565;

  auto sock = unistdpp::FD(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  if (!sock.isValid()) {
    return Error::make("qtfb: couldn't create a socket");
  }
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  strncpy(addr.sun_path, socket_path, sizeof(addr.sun_path) - 1);
  if (connect(sock.fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    return Error::make("qtfb: couldn't connect to AppLoad");
  }

  ClientMessage init{};
  init.type = msg_initialize;
  init.init.framebufferKey = std::atoi(getenv("QTFB_KEY"));
  init.init.framebufferType = format;
  if (send(sock.fd, &init, sizeof(init), 0) == -1) {
    return Error::make("qtfb: couldn't send the init message");
  }

  // AppLoad replies first, then sends the device state (the rotation), which
  // the input side reads.
  ServerMessage reply{};
  do {
    if (recv(sock.fd, &reply, sizeof(reply), 0) < 1) {
      return Error::make("qtfb: no reply from AppLoad");
    }
  } while (reply.type != msg_initialize);

  std::array<char, 20> shmName{};
  snprintf(
    shmName.data(), shmName.size(), "/qtfb_%d", reply.init.shmKeyDefined);
  auto shm = unistdpp::FD(shm_open(shmName.data(), O_RDWR, 0));
  if (!shm.isValid()) {
    return Error::make("qtfb: couldn't open the shared memory");
  }
  auto* memory = static_cast<uint8_t*>(mmap(nullptr,
                                            reply.init.shmSize,
                                            PROT_READ | PROT_WRITE,
                                            MAP_SHARED,
                                            shm.fd,
                                            0));
  if (memory == MAP_FAILED) {
    return Error::make("qtfb: couldn't map the shared memory");
  }

  constexpr auto components = 2; // RGB565
  Canvas canvas(
    memory, size.width, size.height, size.width * components, components);
  auto fb = FrameBuffer(Qtfb, std::move(sock), canvas);
  fb.mapSize = reply.init.shmSize;
  return fb;
}

void
FrameBuffer::doQtfbUpdate(Rect region,
                          Waveform waveform,
                          UpdateFlags flags) const {
  using namespace qtfb::proto;

  const auto mode = [&] {
    switch (waveform) {
      case Waveform::A2:
        return refresh_ufast;
      case Waveform::DU:
        return refresh_fast;
      case Waveform::GC16:
        return refresh_content;
      default:
      case Waveform::GC16Fast:
        return refresh_ui;
    }
  }();
  if (mode != refreshMode) {
    ClientMessage msg{};
    msg.type = msg_set_refresh_mode;
    msg.refreshMode = mode;
    send(fd.fd, &msg, sizeof(msg), MSG_NOSIGNAL);
    refreshMode = mode;
  }

  ClientMessage msg{};
  const auto full = canvas.rect();
  if ((flags & UpdateFlags::Sync) != 0 && region.topLeft == full.topLeft &&
      region.bottomRight == full.bottomRight) {
    msg.type = msg_request_full_refresh;
  } else {
    msg.type = msg_update;
    msg.update = { .type = update_partial,
                   .x = region.topLeft.x,
                   .y = region.topLeft.y,
                   .w = region.width(),
                   .h = region.height() };
  }
  send(fd.fd, &msg, sizeof(msg), MSG_NOSIGNAL);
}

void
FrameBuffer::close() {
  if (type == Qtfb) {
    if (fd.isValid()) { // not moved from
      munmap(canvas.memory(), mapSize);
      qtfb::proto::ClientMessage msg{};
      msg.type = qtfb::proto::msg_terminate;
      send(fd.fd, &msg, sizeof(msg), MSG_NOSIGNAL);
    }
  } else if (canvas.memory() != nullptr && fd.isValid()) {
    munmap(canvas.memory(), canvas.totalSize());
  }
  canvas = Canvas{};
}

void
FrameBuffer::doUpdate(Rect region, Waveform waveform, UpdateFlags flags) const {
  if (type == Qtfb) {
    doQtfbUpdate(region, waveform, flags);
    return;
  }
  auto update = makeUpdateData(type, region, waveform, flags);
  (void)unistdpp::ioctl<mxcfb_update_data*>(fd, MXCFB_SEND_UPDATE, &update);
  logUpdate(waveform, update);
}

void
FrameBuffer::doUpdates(const std::vector<UpdateRegion>& updates) const {
  if (type != rM2Stuff) { // incl. Qtfb: one message per region
    for (const auto& update : updates) {
      if (!update.region.empty()) {
        doUpdate(update.region, update.waveform, update.flags);
      }
    }
    return;
  }

  std::vector<mxcfb_update_data> batch;
  batch.reserve(updates.size());
  for (const auto& update : updates) {
    if (update.region.empty()) {
      continue;
    }
    auto data =
      makeUpdateData(type, update.region, update.waveform, update.flags);
    logUpdate(update.waveform, data);
    batch.push_back(data);
  }

  if (batch.empty()) {
    return;
  }

  rm2_update_batch req{ .updates = batch.data(),
                        .count = static_cast<int>(batch.size()) };
  (void)unistdpp::ioctl<rm2_update_batch*>(fd, RM2FB_SEND_UPDATES, &req);
}

} // namespace rmlib::fb
