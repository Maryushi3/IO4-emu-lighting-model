#include "usb_devices.h"

#include <avr/pgmspace.h>
#include <string.h>

#if !defined(USBCON) || !defined(PLUGGABLE_USB_ENABLED)
#error "This firmware needs a native-USB AVR (ATmega32u4) with PluggableUSB."
#endif

UsbIdentity usbIdentity;
Io4Hid io4Hid;
NkroKeyboard nkroKeyboard;

// HID class requests
#define HIDREQ_GET_REPORT 0x01
#define HIDREQ_GET_IDLE 0x02
#define HIDREQ_GET_PROTOCOL 0x03
#define HIDREQ_SET_REPORT 0x09
#define HIDREQ_SET_IDLE 0x0A
#define HIDREQ_SET_PROTOCOL 0x0B

#define HID_DESC_TYPE_HID 0x21
#define HID_DESC_TYPE_REPORT 0x22
#define HID_REPORT_TYPE_INPUT 1
#define HID_REPORT_TYPE_OUTPUT 2

// ---------------------------------------------------------------------------
// Low-level helpers
// ---------------------------------------------------------------------------

// Writes one packet to an IN endpoint and hands it to the hardware, without
// the trailing zero-length packet that USB_Send() adds after a full packet.
// requireIdle: only write if no earlier packet is still waiting (NBUSBK = 0).
static bool epWritePacket(uint8_t ep, const void *data, uint8_t len, bool requireIdle) {
  if (!USBDevice.configured()) return false;
  const uint8_t *p = (const uint8_t *)data;
  bool ok = false;
  uint8_t sreg = SREG;
  cli();
  UENUM = ep;
  if ((UEINTX & _BV(RWAL)) && (!requireIdle || (UESTA0X & 0x03) == 0)) {
    while (len--) UEDATX = *p++;
    UEINTX = 0x3A;  // clear TXINI and FIFOCON: send this bank
    ok = true;
  }
  SREG = sreg;
  return ok;
}

// Reads one packet from an OUT endpoint. Returns the packet length, or -1 if
// none is waiting. Bytes past maxLen are discarded.
static int epReadPacket(uint8_t ep, uint8_t *buf, uint8_t maxLen) {
  if (!USBDevice.configured()) return -1;
  int n = -1;
  uint8_t sreg = SREG;
  cli();
  UENUM = ep;
  if (UEINTX & _BV(RXOUTI)) {
    uint8_t count = UEBCLX;
    n = count;
    for (uint8_t i = 0; i < count; i++) {
      uint8_t b = UEDATX;
      if (i < maxLen) buf[i] = b;
    }
    UEINTX = 0x6B;  // clear RXOUTI and FIFOCON: free this bank
  }
  SREG = sreg;
  return n < 0 ? -1 : (n > maxLen ? maxLen : n);
}

int cdcReadPacket(uint8_t *buf) { return epReadPacket(CDC_RX, buf, 64); }

// The core ends a control IN transfer with the ClearIN() in its ISR. If the
// data is a multiple of 64 bytes and shorter than wLength, the host needs a
// zero-length packet, which the core never sends. Call after sending `sent`
// bytes. Runs in the USB ISR, EP0 selected.
static void controlZlpIfNeeded(uint16_t sent, uint16_t wLength) {
  if (sent == 0 || sent >= wLength || (sent & 0x3F) != 0) return;
  while (!(UEINTX & (_BV(TXINI) | _BV(RXOUTI)))) {
  }
  if (UEINTX & _BV(TXINI)) UEINTX = ~_BV(TXINI);
}

// Sends a PROGMEM ASCII string as a USB string descriptor (UTF-16LE).
static int sendStringDescriptorP(const char *str, uint16_t wLength) {
  uint8_t len = strlen_P(str);
  if (len > 126) len = 126;
  uint8_t header[2] = {(uint8_t)(2 + 2 * len), USB_STRING_DESCRIPTOR_TYPE};
  if (USB_SendControl(0, header, 2) < 0) return -1;
  for (uint8_t i = 0; i < len; i++) {
    uint8_t ch[2] = {pgm_read_byte(str + i), 0};
    if (USB_SendControl(0, ch, 2) < 0) return -1;
  }
  controlZlpIfNeeded(header[0], wLength);
  return header[0];
}

static uint16_t setupLength(const USBSetup &setup) { return setup.wLength; }

// ---------------------------------------------------------------------------
// UsbIdentity
// ---------------------------------------------------------------------------

void UsbIdentity::configure(uint16_t vid, uint16_t pid, uint16_t bcd, const char *manufacturer,
                            const char *product, const char *serial) {
  vid_ = vid;
  pid_ = pid;
  bcd_ = bcd;
  manufacturer_ = manufacturer;
  product_ = product;
  serial_ = serial;
}

int UsbIdentity::getDescriptor(USBSetup &setup) {
  if (setup.bmRequestType != (REQUEST_DEVICETOHOST | REQUEST_STANDARD | REQUEST_DEVICE)) return 0;

  if (setup.wValueH == USB_DEVICE_DESCRIPTOR_TYPE) {
    // Class EF/02/01 (IAD) because the CDC function uses an IAD.
    DeviceDescriptor desc = D_DEVICE(0xEF, 0x02, 0x01, 64, vid_, pid_, bcd_, IMANUFACTURER,
                                     IPRODUCT, (uint8_t)(serial_ ? ISERIAL : 0), 1);
    return USB_SendControl(0, &desc, sizeof(desc));
  }

  if (setup.wValueH == USB_STRING_DESCRIPTOR_TYPE) {
    switch (setup.wValueL) {
      case IMANUFACTURER:
        return sendStringDescriptorP(manufacturer_, setupLength(setup));
      case IPRODUCT:
        return sendStringDescriptorP(product_, setupLength(setup));
      case ISERIAL:
        if (!serial_) return 0;
        return sendStringDescriptorP(serial_, setupLength(setup));
      default:
        return 0;  // 0 = language IDs, handled by the core
    }
  }
  return 0;
}

// ---------------------------------------------------------------------------
// IO4 HID
// ---------------------------------------------------------------------------

// Report descriptor from GEEKiDoS/ongeeki-firmware main/src/usb/desc.hpp.
static const uint8_t io4ReportDescriptor[] PROGMEM = {
    0x05, 0x01,                    // Usage Page (Generic Desktop Ctrls)
    0x09, 0x04,                    // Usage (Joystick)
    0xA1, 0x01,                    // Collection (Application)
    0x85, 0x01,                    //   Report ID (1)
    0x09, 0x01,                    //   Usage (Pointer)
    0xA1, 0x00,                    //   Collection (Physical)
    0x09, 0x30,                    //     Usage (X)
    0x09, 0x31,                    //     Usage (Y)
    0x09, 0x30,                    //     Usage (X)
    0x09, 0x31,                    //     Usage (Y)
    0x09, 0x30,                    //     Usage (X)
    0x09, 0x31,                    //     Usage (Y)
    0x09, 0x30,                    //     Usage (X)
    0x09, 0x31,                    //     Usage (Y)
    0x09, 0x33,                    //     Usage (Rx)
    0x09, 0x34,                    //     Usage (Ry)
    0x09, 0x33,                    //     Usage (Rx)
    0x09, 0x34,                    //     Usage (Ry)
    0x09, 0x36,                    //     Usage (Slider)
    0x09, 0x36,                    //     Usage (Slider)
    0x15, 0x00,                    //     Logical Minimum (0)
    0x27, 0xFF, 0xFF, 0x00, 0x00,  //     Logical Maximum (65535)
    0x35, 0x00,                    //     Physical Minimum (0)
    0x47, 0xFF, 0xFF, 0x00, 0x00,  //     Physical Maximum (65535)
    0x95, 0x0E,                    //     Report Count (14)
    0x75, 0x10,                    //     Report Size (16)
    0x81, 0x02,                    //     Input (Data,Var,Abs)
    0xC0,                          //   End Collection
    0x05, 0x02,                    //   Usage Page (Sim Ctrls)
    0x05, 0x09,                    //   Usage Page (Button)
    0x19, 0x01,                    //   Usage Minimum (0x01)
    0x29, 0x30,                    //   Usage Maximum (0x30)
    0x15, 0x00,                    //   Logical Minimum (0)
    0x25, 0x01,                    //   Logical Maximum (1)
    0x45, 0x01,                    //   Physical Maximum (1)
    0x75, 0x01,                    //   Report Size (1)
    0x95, 0x30,                    //   Report Count (48)
    0x81, 0x02,                    //   Input (Data,Var,Abs)
    0x09, 0x00,                    //   Usage (0x00)
    0x75, 0x08,                    //   Report Size (8)
    0x95, 0x1D,                    //   Report Count (29)
    0x81, 0x01,                    //   Input (Const,Array,Abs)
    0x06, 0xA0, 0xFF,              //   Usage Page (Vendor Defined 0xFFA0)
    0x09, 0x00,                    //   Usage (0x00)
    0x85, 0x10,                    //   Report ID (16)
    0xA1, 0x01,                    //   Collection (Application)
    0x09, 0x00,                    //     Usage (0x00)
    0x15, 0x00,                    //     Logical Minimum (0)
    0x26, 0xFF, 0x00,              //     Logical Maximum (255)
    0x75, 0x08,                    //     Report Size (8)
    0x95, 0x3F,                    //     Report Count (63)
    0x91, 0x02,                    //     Output (Data,Var,Abs)
    0xC0,                          //   End Collection
    0xC0,                          // End Collection
};

#define IO4_CMD_SET_COMM_TIMEOUT 0x01
#define IO4_CMD_SET_SAMPLING_COUNT 0x02
#define IO4_CMD_CLEAR_BOARD_STATUS 0x03
#define IO4_CMD_SET_GENERAL_OUTPUT 0x04
#define IO4_CMD_SET_PWM_OUTPUT 0x05
#define IO4_CMD_SET_UNIQUE_OUTPUT 0x41
#define IO4_CMD_UPDATE_FIRMWARE 0x85
#define IO4_OUT_REPORT_ID 0x10

Io4Hid::Io4Hid()
    : PluggableUSBModule(2, 1, ep_types_), system_status_(0x02), coin_clear_(false), idle_(0) {
  ep_types_[0] = EP_TYPE_INTERRUPT_IN;
  ep_types_[1] = EP_TYPE_INTERRUPT_OUT;
  memset(&last_report_, 0, sizeof(last_report_));
  last_report_.report_id = 0x01;
}

int Io4Hid::getInterface(uint8_t *interfaceCount) {
  *interfaceCount += 1;
  const uint16_t rlen = sizeof(io4ReportDescriptor);
  const uint8_t desc[] = {
      // Interface: HID, no subclass/protocol, 2 endpoints, iInterface = product
      // string. The real board has 0 here, but it is not a composite device.
      9, 4, pluggedInterface, 0, 2, 3, 0, 0, USB_STRING_IPRODUCT,
      // HID descriptor
      9, HID_DESC_TYPE_HID, 0x11, 0x01, 0, 1, HID_DESC_TYPE_REPORT, lowByte(rlen), highByte(rlen),
      // Interrupt IN, 64 bytes, 1 ms
      7, 5, (uint8_t)(0x80 | pluggedEndpoint), 0x03, 64, 0, 1,
      // Interrupt OUT, 64 bytes, 1 ms
      7, 5, (uint8_t)(pluggedEndpoint + 1), 0x03, 64, 0, 1,
  };
  return USB_SendControl(0, desc, sizeof(desc));
}

int Io4Hid::getDescriptor(USBSetup &setup) {
  if (setup.bmRequestType != REQUEST_DEVICETOHOST_STANDARD_INTERFACE) return 0;
  if (setup.wIndex != pluggedInterface) return 0;

  if (setup.wValueH == HID_DESC_TYPE_REPORT) {
    int n = USB_SendControl(TRANSFER_PGM, io4ReportDescriptor, sizeof(io4ReportDescriptor));
    if (n > 0) controlZlpIfNeeded(n, setup.wLength);
    return n;
  }
  if (setup.wValueH == HID_DESC_TYPE_HID) {
    const uint16_t rlen = sizeof(io4ReportDescriptor);
    const uint8_t desc[] = {9,    HID_DESC_TYPE_HID, 0x11, 0x01, 0, 1, HID_DESC_TYPE_REPORT,
                            lowByte(rlen), highByte(rlen)};
    return USB_SendControl(0, desc, sizeof(desc));
  }
  return 0;
}

bool Io4Hid::setup(USBSetup &setup) {
  if (setup.wIndex != pluggedInterface) return false;
  const uint8_t request = setup.bRequest;

  if (setup.bmRequestType == REQUEST_DEVICETOHOST_CLASS_INTERFACE) {
    if (request == HIDREQ_GET_REPORT) {
      USB_SendControl(0, &last_report_, sizeof(last_report_));
      return true;
    }
    if (request == HIDREQ_GET_IDLE) {
      USB_SendControl(0, &idle_, 1);
      return true;
    }
    if (request == HIDREQ_GET_PROTOCOL) {
      uint8_t protocol = 1;  // report protocol
      USB_SendControl(0, &protocol, 1);
      return true;
    }
  }

  if (setup.bmRequestType == REQUEST_HOSTTODEVICE_CLASS_INTERFACE) {
    if (request == HIDREQ_SET_IDLE) {
      idle_ = setup.wValueH;
      return true;
    }
    if (request == HIDREQ_SET_PROTOCOL) {
      return true;
    }
    if (request == HIDREQ_SET_REPORT) {
      // Output report through EP0 (used by hosts that ignore the OUT endpoint).
      uint8_t buf[64];
      uint16_t len = setup.wLength;
      if (len > sizeof(buf)) return false;
      USB_RecvControl(buf, len);
      if (setup.wValueH == HID_REPORT_TYPE_OUTPUT) handleOutput(buf, len);
      return true;
    }
  }
  return false;
}

void Io4Hid::handleOutput(const uint8_t *data, uint8_t len) {
  if (len < 2 || data[0] != IO4_OUT_REPORT_ID) return;
  switch (data[1]) {
    case IO4_CMD_SET_COMM_TIMEOUT:
    case IO4_CMD_SET_SAMPLING_COUNT:
      system_status_ = 0x30;
      break;
    case IO4_CMD_CLEAR_BOARD_STATUS:
      system_status_ = 0x00;
      coin_clear_ = true;
      break;
    case IO4_CMD_SET_GENERAL_OUTPUT:
    case IO4_CMD_SET_PWM_OUTPUT:
    case IO4_CMD_SET_UNIQUE_OUTPUT:
    case IO4_CMD_UPDATE_FIRMWARE:
    default:
      break;  // accepted and ignored
  }
}

bool Io4Hid::takeCoinClear() {
  uint8_t sreg = SREG;
  cli();
  bool v = coin_clear_;
  coin_clear_ = false;
  SREG = sreg;
  return v;
}

bool Io4Hid::ready() const {
  if (!USBDevice.configured()) return false;
  uint8_t sreg = SREG;
  cli();
  UENUM = pluggedEndpoint;
  bool idle = (UEINTX & _BV(RWAL)) && (UESTA0X & 0x03) == 0;
  SREG = sreg;
  return idle;
}

bool Io4Hid::sendReport(Io4InputReport &report) {
  report.system_status = system_status_;
  if (!epWritePacket(pluggedEndpoint, &report, sizeof(report), true)) return false;
  uint8_t sreg = SREG;
  cli();
  last_report_ = report;
  SREG = sreg;
  return true;
}

void Io4Hid::poll() {
  uint8_t buf[64];
  // Drain both banks if the host sent several reports.
  for (uint8_t i = 0; i < 2; i++) {
    int n = epReadPacket(pluggedEndpoint + 1, buf, sizeof(buf));
    if (n < 0) break;
    handleOutput(buf, (uint8_t)n);
  }
}

// ---------------------------------------------------------------------------
// NKRO keyboard
// ---------------------------------------------------------------------------

static const uint8_t kbReportDescriptor[] PROGMEM = {
    0x05, 0x01,  // Usage Page (Generic Desktop)
    0x09, 0x06,  // Usage (Keyboard)
    0xA1, 0x01,  // Collection (Application)
    // Modifier byte
    0x05, 0x07,  //   Usage Page (Keyboard/Keypad)
    0x19, 0xE0,  //   Usage Minimum (Left Control)
    0x29, 0xE7,  //   Usage Maximum (Right GUI)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x01,  //   Logical Maximum (1)
    0x75, 0x01,  //   Report Size (1)
    0x95, 0x08,  //   Report Count (8)
    0x81, 0x02,  //   Input (Data,Var,Abs)
    // Key bitmap, usages 0x00-0x77 (includes F13-F24)
    0x19, 0x00,  //   Usage Minimum (0)
    0x29, 0x77,  //   Usage Maximum (0x77)
    0x95, 0x78,  //   Report Count (120)
    0x81, 0x02,  //   Input (Data,Var,Abs)
    // LED output report (accepted and ignored)
    0x05, 0x08,  //   Usage Page (LEDs)
    0x19, 0x01,  //   Usage Minimum (Num Lock)
    0x29, 0x05,  //   Usage Maximum (Kana)
    0x95, 0x05,  //   Report Count (5)
    0x91, 0x02,  //   Output (Data,Var,Abs)
    0x95, 0x01,  //   Report Count (1)
    0x75, 0x03,  //   Report Size (3)
    0x91, 0x01,  //   Output (Const)
    0xC0,        // End Collection
};

NkroKeyboard::NkroKeyboard() : PluggableUSBModule(1, 1, ep_type_), dirty_(false), idle_(0) {
  ep_type_[0] = EP_TYPE_INTERRUPT_IN;
  memset(report_, 0, sizeof(report_));
}

int NkroKeyboard::getInterface(uint8_t *interfaceCount) {
  *interfaceCount += 1;
  const uint16_t rlen = sizeof(kbReportDescriptor);
  const uint8_t desc[] = {
      9, 4, pluggedInterface, 0, 1, 3, 0, 0, 0,
      9, HID_DESC_TYPE_HID, 0x11, 0x01, 0, 1, HID_DESC_TYPE_REPORT, lowByte(rlen), highByte(rlen),
      7, 5, (uint8_t)(0x80 | pluggedEndpoint), 0x03, USB_EP_SIZE, 0, 1,
  };
  return USB_SendControl(0, desc, sizeof(desc));
}

int NkroKeyboard::getDescriptor(USBSetup &setup) {
  if (setup.bmRequestType != REQUEST_DEVICETOHOST_STANDARD_INTERFACE) return 0;
  if (setup.wIndex != pluggedInterface) return 0;
  if (setup.wValueH == HID_DESC_TYPE_REPORT) {
    int n = USB_SendControl(TRANSFER_PGM, kbReportDescriptor, sizeof(kbReportDescriptor));
    if (n > 0) controlZlpIfNeeded(n, setup.wLength);
    return n;
  }
  if (setup.wValueH == HID_DESC_TYPE_HID) {
    const uint16_t rlen = sizeof(kbReportDescriptor);
    const uint8_t desc[] = {9,    HID_DESC_TYPE_HID, 0x11, 0x01, 0, 1, HID_DESC_TYPE_REPORT,
                            lowByte(rlen), highByte(rlen)};
    return USB_SendControl(0, desc, sizeof(desc));
  }
  return 0;
}

bool NkroKeyboard::setup(USBSetup &setup) {
  if (setup.wIndex != pluggedInterface) return false;
  const uint8_t request = setup.bRequest;
  if (setup.bmRequestType == REQUEST_DEVICETOHOST_CLASS_INTERFACE) {
    if (request == HIDREQ_GET_REPORT) {
      USB_SendControl(0, report_, sizeof(report_));
      return true;
    }
    if (request == HIDREQ_GET_IDLE) {
      USB_SendControl(0, &idle_, 1);
      return true;
    }
    if (request == HIDREQ_GET_PROTOCOL) {
      uint8_t protocol = 1;
      USB_SendControl(0, &protocol, 1);
      return true;
    }
  }
  if (setup.bmRequestType == REQUEST_HOSTTODEVICE_CLASS_INTERFACE) {
    if (request == HIDREQ_SET_IDLE) {
      idle_ = setup.wValueH;
      return true;
    }
    if (request == HIDREQ_SET_PROTOCOL) return true;
    if (request == HIDREQ_SET_REPORT) {
      uint8_t buf[8];
      uint16_t len = setup.wLength;
      if (len > sizeof(buf)) return false;
      USB_RecvControl(buf, len);  // keyboard LEDs: ignored
      return true;
    }
  }
  return false;
}

void NkroKeyboard::setKeys(const uint8_t *usages, uint8_t count) {
  uint8_t next[sizeof(report_)];
  memset(next, 0, sizeof(next));
  for (uint8_t i = 0; i < count; i++) {
    uint8_t u = usages[i];
    if (u < 0x04 || u > 0x77) continue;
    next[1 + (u >> 3)] |= (uint8_t)(1 << (u & 7));
  }
  if (memcmp(next, report_, sizeof(report_)) != 0) {
    uint8_t sreg = SREG;
    cli();
    memcpy(report_, next, sizeof(report_));
    SREG = sreg;
    dirty_ = true;
  }
  task();
}

void NkroKeyboard::task() {
  if (!dirty_) return;
  if (epWritePacket(pluggedEndpoint, report_, sizeof(report_), false)) dirty_ = false;
}
