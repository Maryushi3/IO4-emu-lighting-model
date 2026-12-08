// USB interfaces plugged into the Arduino AVR core (PluggableUSB).
//
// Only the interfaces of the active input mode are plugged (in initVariant(),
// before USBDevice.attach()):
//   IO4 mode:      CDC (core) + identity + IO4 HID (IN + OUT) = 5 endpoints
//   keyboard mode: CDC (core) + identity + NKRO keyboard      = 4 endpoints
//
// The stock HID/Keyboard libraries are not used: Keyboard plugs itself from a
// global constructor, HID has no OUT endpoint, and the core's USB_Send() adds
// a zero-length packet after a full 64-byte report and can block for 250 ms.
#pragma once

#include <Arduino.h>
#include <PluggableUSB.h>

// Serves the device descriptor and the string descriptors, so VID/PID and
// strings follow the input mode at runtime. Has no interface or endpoint.
class UsbIdentity : public PluggableUSBModule {
 public:
  UsbIdentity() : PluggableUSBModule(0, 0, nullptr) {}
  // All strings in PROGMEM. serial may be nullptr: the device then reports
  // no serial number (iSerialNumber 0), like the real IO4.
  void configure(uint16_t vid, uint16_t pid, uint16_t bcd, const char *manufacturer,
                 const char *product, const char *serial);
  bool begin() { return PluggableUSB().plug(this); }

 protected:
  bool setup(USBSetup &) override { return false; }
  int getInterface(uint8_t *) override { return 0; }
  int getDescriptor(USBSetup &setup) override;
  uint8_t getShortName(char *) override { return 0; }

 private:
  uint16_t vid_, pid_, bcd_;
  const char *manufacturer_, *product_, *serial_;
};

// String index used as iInterface for the IO4 HID interface (same text as
// iProduct: Windows may report the interface string for a HID collection of
// a composite device).
#define USB_STRING_IPRODUCT 2

#pragma pack(push, 1)
struct Io4InputReport {
  uint8_t report_id;  // 0x01
  uint16_t adcs[8];
  uint16_t spinners[4];
  uint16_t chutes[2];  // chutes[0]: low byte condition, high byte coin count
  uint16_t buttons[2];
  uint8_t system_status;
  uint8_t usb_status;
  uint8_t unique_input[29];
};
#pragma pack(pop)
static_assert(sizeof(Io4InputReport) == 64, "IO4 input report size");

// Reads one packet from the CDC (serial port) OUT endpoint into buf (64
// bytes). Returns its length, 0 for a zero-length packet, or -1 if none is
// waiting. Use this instead of Serial.read()/USB_Recv(): the core never frees
// the endpoint bank after a zero-length packet, and the host sends one after
// every write whose length is a multiple of 64. Reception then stops for good.
int cdcReadPacket(uint8_t *buf);

// SEGA 837-15257 "IO4" emulation.
class Io4Hid : public PluggableUSBModule {
 public:
  Io4Hid();
  bool begin() { return PluggableUSB().plug(this); }

  // True if no packet is waiting in the IN endpoint, so a report built now
  // reaches the host at its next poll (fresh data, at most one queued).
  bool ready() const;
  // Queues the report (system_status is filled in). Non-blocking. Returns
  // true if queued.
  bool sendReport(Io4InputReport &report);
  // Reads output reports that came in on the interrupt OUT endpoint.
  void poll();

  uint8_t systemStatus() const { return system_status_; }
  // True once after a CLEAR_BOARD_STATUS command (coin counts must be reset).
  bool takeCoinClear();

 protected:
  bool setup(USBSetup &setup) override;
  int getInterface(uint8_t *interfaceCount) override;
  int getDescriptor(USBSetup &setup) override;
  uint8_t getShortName(char *) override { return 0; }

 private:
  void handleOutput(const uint8_t *data, uint8_t len);

  uint8_t ep_types_[2];
  volatile uint8_t system_status_;
  volatile bool coin_clear_;
  uint8_t idle_;
  Io4InputReport last_report_;  // for GET_REPORT on EP0
};

// Keyboard with an NKRO bitmap report (usages 0x00-0x77, F24 = 0x73 included),
// so the 6 beams and the 3 buttons can all be held at once.
#define KB_BITMAP_BYTES 15
class NkroKeyboard : public PluggableUSBModule {
 public:
  NkroKeyboard();
  bool begin() { return PluggableUSB().plug(this); }

  // Sets the full key state (HID usages 0x04-0x77, others are ignored).
  // Sends a report when the state changed, retries on later calls if the
  // endpoint was busy. Non-blocking.
  void setKeys(const uint8_t *usages, uint8_t count);
  void releaseAll() { setKeys(nullptr, 0); }
  void task();  // retries a pending report

 protected:
  bool setup(USBSetup &setup) override;
  int getInterface(uint8_t *interfaceCount) override;
  int getDescriptor(USBSetup &setup) override;
  uint8_t getShortName(char *) override { return 0; }

 private:
  uint8_t ep_type_[1];
  uint8_t report_[1 + KB_BITMAP_BYTES];  // modifiers + bitmap
  bool dirty_;
  uint8_t idle_;
};

extern UsbIdentity usbIdentity;
extern Io4Hid io4Hid;
extern NkroKeyboard nkroKeyboard;
