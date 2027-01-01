// A controller that halo3_pc.cpp holds: the input driver "commands". The engine loads its drivers as modules.

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <string_view>
#include <vector>

#include <rex/driver_module.h>
#include <rex/driver_registration.h>
#include <rex/hid/input_driver.h>

namespace {

int64_t Now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::atomic<uint16_t> g_buttons{0};
std::atomic<int64_t> g_until{0};
std::atomic<uint32_t> g_sticks{0};  // four bytes, from -127 to 127: left x and y, right x and y
std::atomic<int64_t> g_sticks_until{0};

class Pad final : public rex::hid::IInputDriver {
 public:
  std::string_view GetName() const override { return "commands"; }
  rex::Result<void> Initialize(rex::IDriverContext&) override { return rex::Ok(); }
  void Shutdown() override {}
  uint64_t GetDeviceRevision() const override { return 1; }
  void EnumerateDevices(std::vector<rex::hid::PadDevice>& out) override {
    rex::hid::PadDevice device;
    device.id = kPad;
    device.name = "Commands";
    device.identity.serial = "commands";
    out.push_back(std::move(device));
  }
  rex::Result<rex::hid::PadState> GetDeviceState(rex::hid::PadDeviceID) override {
    rex::hid::PadState state;
    const int64_t now = Now();
    if (now < g_until.load()) {
      state.buttons = g_buttons.load() & ~kTrigger;
      state.right_trigger = g_buttons.load() & kTrigger ? 0xFF : 0;
    }
    if (now < g_sticks_until.load()) {
      const uint32_t s = g_sticks.load();
      state.thumb_lx = int16_t(int8_t(s) * 258);
      state.thumb_ly = int16_t(int8_t(s >> 8) * 258);
      state.thumb_rx = int16_t(int8_t(s >> 16) * 258);
      state.thumb_ry = int16_t(int8_t(s >> 24) * 258);
    }
    return state;
  }
  rex::Result<rex::hid::PadCapabilities> GetDeviceCapabilities(rex::hid::PadDeviceID) override {
    rex::hid::PadCapabilities c;
    c.supported.buttons = 0xF3FF;
    c.supported.left_trigger = c.supported.right_trigger = 0xFF;
    c.supported.thumb_lx = c.supported.thumb_ly = c.supported.thumb_rx = c.supported.thumb_ry = -1;
    c.motors = {0xFFFF, 0xFFFF};
    return c;
  }
  rex::Result<void> SetDeviceVibration(rex::hid::PadDeviceID, const rex::hid::PadVibration&) override { return rex::Ok(); }

 private:
  static constexpr rex::hid::PadDeviceID kPad{1};
  static constexpr uint16_t kTrigger = 0x0800;  // RT: a bit no button has
};

constexpr std::array<rex::DriverRegistration, 1> kDrivers = {rex::DriverRegistration{
    rex::DriverType::kInput, "commands", {}, [] { return std::unique_ptr<rex::IDriver>(std::make_unique<Pad>()); }}};

}  // namespace

__attribute__((visibility("default"))) void Halo3PadHold(uint16_t buttons, int ms) {
  g_buttons = buttons;
  g_until = Now() + ms;
}

__attribute__((visibility("default"))) void Halo3PadSticks(uint32_t sticks, int ms) {
  g_sticks = sticks;
  g_sticks_until = Now() + ms;
}

class CommandsModule final : public rex::Module, public rex::IDriverModule {
 public:
  REX_MODULE_NAME("rexhid-commands")
  REX_SERVES(::rex::IDriverModule)
  std::span<const rex::DriverRegistration> GetDrivers() const override { return kDrivers; }
};
REX_DECLARE_MODULE(CommandsModule)
