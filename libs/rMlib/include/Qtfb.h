#pragma once

// Client side of AppLoad's qtfb protocol, used on the Paper Pro family: the
// app draws into shared memory that AppLoad shows inside xochitl, and AppLoad
// sends back touch, pen and rotation events over the same socket.
// Layouts mirror AppLoad's src/qtfb/common.h (GPL-3.0, asivery/rm-appload).

#include "Error.h"
#include "MathUtil.h"

#include <cstddef>
#include <cstdint>

namespace rmlib::qtfb {

namespace proto {
constexpr auto socket_path = "/tmp/qtfb.sock";

enum : uint8_t {
  msg_initialize = 0,
  msg_update = 1,
  msg_custom_initialize = 2,
  msg_terminate = 3,
  msg_user_input = 4,
  msg_set_refresh_mode = 5,
  msg_request_full_refresh = 6,
  msg_device_state_changed = 7,
  msg_device_state_init = 8,
};

enum : uint8_t {
  fmt_rmpp_rgb565 = 3,
  fmt_rmppm_rgb565 = 6,
};

enum : int { update_all = 0, update_partial = 1 };

enum : int {
  refresh_ufast = 0,
  refresh_fast = 1,
  refresh_animate = 2,
  refresh_content = 3,
  refresh_ui = 4,
};

enum : int {
  input_touch_press = 0x10,
  input_touch_release = 0x11,
  input_touch_update = 0x12,
  input_pen_press = 0x20,
  input_pen_release = 0x21,
  input_pen_update = 0x22,
  input_key_press = 0x30,
  input_key_release = 0x31,
  input_virtual_key_press = 0x40,
  input_virtual_key_release = 0x41,
};

enum : int { state_reason_rotation = 0 };

// AppLoad's FBController::Rotation
enum : int {
  rotation_0 = 0,
  rotation_l90 = 1,
  rotation_r90 = 2,
  rotation_180 = 3
};

struct InitContents {
  int framebufferKey;
  uint8_t framebufferType;
};

struct InitResponseContents {
  int shmKeyDefined;
  size_t shmSize;
};

struct UpdateContents {
  int type;
  int x, y, w, h;
};

struct UserInputContents {
  int inputType;
  int devId;
  int x, y, d;
};

struct DeviceStateContents {
  int reason;
  int value;
};

struct ClientMessage {
  uint8_t type;
  union {
    InitContents init;
    UpdateContents update;
    int refreshMode;
  };
};

struct ServerMessage {
  uint8_t type;
  union {
    InitResponseContents init;
    UserInputContents userInput;
    DeviceStateContents deviceState;
  };
};
} // namespace proto

/// Whether this process was started by AppLoad as a qtfb app.
bool
isQtfbApp();

/// The rotation AppLoad asks for, as the rotation to draw the app's content
/// with on the (portrait) framebuffer.
Rotation
fromAppLoadRotation(int rotation);

} // namespace rmlib::qtfb
