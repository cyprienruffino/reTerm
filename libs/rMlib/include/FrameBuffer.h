#pragma once

#include "Canvas.h"
#include "Error.h"

#include <unistdpp/unistdpp.h>

#include <vector>

namespace rmlib {
struct UpdateRegion;
} // namespace rmlib

namespace rmlib::fb {

// E-ink waveforms, from the fastest (A2, black and white) to the cleanest
// (GC16). Under AppLoad they become qtfb's refresh modes.
enum class Waveform { DU = 0, GC16 = 1, GC16Fast = 2, A2 = 3 };

enum UpdateFlags {
  None = 0,
  Sync = 1,     // block until the update completes
  FastDraw = 2, // skip the dependency wait against other FastDraw updates
};

struct FrameBuffer {
  // Qtfb: AppLoad's shared framebuffer on the Paper Pro family. Emulated: an
  // SDL window on a PC (EMULATE builds).
  enum Type { Qtfb, Emulated }; // NOLINT

  /// Opens the framebuffer.
  static ErrorOr<FrameBuffer> open(std::optional<Size> requestedSize = {});

  FrameBuffer(FrameBuffer&& other) = default;

  FrameBuffer(const FrameBuffer&) = delete;
  FrameBuffer& operator=(const FrameBuffer&) = delete;

  FrameBuffer& operator=(FrameBuffer&& other) = default;

  /// Closes the framebuffer and unmaps the memory.
  ~FrameBuffer() { close(); }

  void doUpdate(Rect region, Waveform waveform, UpdateFlags flags) const;

  // Submits every region, one message each.
  void doUpdates(const std::vector<UpdateRegion>& updates) const;

  void doUpdate(const Canvas& subCanvas,
                Waveform waveform,
                UpdateFlags flags) const {

    assert(canvas.memory() <= subCanvas.memory() &&
           subCanvas.memory() < (canvas.memory() + canvas.totalSize()));

    std::ptrdiff_t memDiff = subCanvas.memory() - canvas.memory();
    Point topleft = { .x = static_cast<int>(memDiff % canvas.lineSize()) /
                           canvas.components(),
                      .y = static_cast<int>(memDiff / canvas.lineSize()) };
    doUpdate(
      { topleft,
        topleft + rotate(subCanvas.rotation(), subCanvas.size()).toPoint() },
      waveform,
      flags);
  }

  void drawText(std::string_view text,
                Point location,
                int size = default_text_size,
                Waveform waveform = Waveform::GC16Fast,
                UpdateFlags flags = UpdateFlags::None) {
    auto textSize = Canvas::getTextSize(text, size);
    canvas.drawText(text, location, size);
    doUpdate({ location, location + textSize.toPoint() }, waveform, flags);
  }

  void clear() {
    canvas.set(white);
    doUpdate(canvas.rect(), Waveform::GC16Fast, UpdateFlags::None);
  }

  // members
  Type type;
  unistdpp::FD fd; // the qtfb socket, for Qtfb
  Canvas canvas;

private:
  FrameBuffer(Type type, unistdpp::FD fd, Canvas canvas)
    : type(type), fd(std::move(fd)), canvas(std::move(canvas)) {}

  void close();

  static ErrorOr<FrameBuffer> openQtfb();
  void doQtfbUpdate(Rect region, Waveform waveform, UpdateFlags flags) const;

  size_t mapSize = 0;           // the shared memory's size, for Qtfb
  mutable int refreshMode = -1; // the last one sent, for Qtfb

  static ErrorOr<Type> detectType();
};

} // namespace rmlib::fb
