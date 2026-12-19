#include "FrameBuffer.h"
#include "Device.h"
#include "Qtfb.h"
#include "UI/Util.h"

#include <unistdpp/file.h>

#include <iostream>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace rmlib::fb {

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
      return Error::make(
        "Unsupported device: this runs on the reMarkable Paper Pro family");
  }
}

ErrorOr<FrameBuffer>
FrameBuffer::open(std::optional<Size> /*requestedSize*/) {
  TRY(detectType());
  return openQtfb();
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
  if (fd.isValid()) { // not moved from
    munmap(canvas.memory(), mapSize);
    qtfb::proto::ClientMessage msg{};
    msg.type = qtfb::proto::msg_terminate;
    send(fd.fd, &msg, sizeof(msg), MSG_NOSIGNAL);
  }
  canvas = Canvas{};
}

void
FrameBuffer::doUpdate(Rect region, Waveform waveform, UpdateFlags flags) const {
  doQtfbUpdate(region, waveform, flags);
}

void
FrameBuffer::doUpdates(const std::vector<UpdateRegion>& updates) const {
  for (const auto& update : updates) {
    if (!update.region.empty()) {
      doUpdate(update.region, update.waveform, update.flags);
    }
  }
}

} // namespace rmlib::fb
