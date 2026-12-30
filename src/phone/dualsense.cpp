#include "phone/dualsense.h"

#include <cfgmgr32.h>
#include <hidsdi.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <utility>

#include "phone/phone_app.h"
#include "plugin/log.h"

namespace {

constexpr USHORT kSony = 0x054C, kDualSense = 0x0CE6, kDualSenseEdge = 0x0DF2;
constexpr std::size_t kUsbSize = 64, kBluetoothSize = 78;

// The names of the connected HID devices that may be a DualSense, to leave all others alone.
std::vector<std::wstring> candidates() {
  GUID hid{};
  HidD_GetHidGuid(&hid);
  std::vector<wchar_t> list;
  CONFIGRET r = CR_BUFFER_SMALL;
  for (int i = 0; i < 3 && r == CR_BUFFER_SMALL; ++i) {  // it may grow in between
    ULONG size = 0;
    if (CM_Get_Device_Interface_List_SizeW(&size, &hid, nullptr,
                                           CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
      return {};
    list.assign(size + 1, L'\0');
    r = CM_Get_Device_Interface_ListW(&hid, nullptr, list.data(), size,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
  }
  if (r != CR_SUCCESS) return {};
  std::vector<std::wstring> out;
  for (const wchar_t* p = list.data(); *p; p += wcslen(p) + 1) {
    std::wstring name = p;
    std::transform(name.begin(), name.end(), name.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    // "vid_054c&pid_0ce6" by USB, "vid&0002054c_pid&0ce6" by Bluetooth
    const auto has = [&name](const wchar_t* s) { return name.find(s) != std::wstring::npos; };
    if (has(L"054c") && (has(L"0ce6") || has(L"0df2"))) out.push_back(std::move(name));
  }
  return out;
}

// How long its reports are, or 0 if it is not a DualSense's gamepad.
std::size_t reportSize(HANDLE file) {
  HIDD_ATTRIBUTES a{.Size = sizeof a};
  if (!HidD_GetAttributes(file, &a) || a.VendorID != kSony ||
      (a.ProductID != kDualSense && a.ProductID != kDualSenseEdge))
    return 0;
  PHIDP_PREPARSED_DATA data = nullptr;
  if (!HidD_GetPreparsedData(file, &data)) return 0;
  HIDP_CAPS caps{};
  const bool ok = HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS;
  HidD_FreePreparsedData(data);
  const bool gamepad = caps.UsagePage == HID_USAGE_PAGE_GENERIC &&
                       (caps.Usage == HID_USAGE_GENERIC_GAMEPAD ||
                        caps.Usage == HID_USAGE_GENERIC_JOYSTICK);
  return ok && gamepad ? caps.InputReportByteLength : 0;
}

}  // namespace

std::optional<std::uint32_t> dualSenseButtons(std::span<const std::uint8_t> report) {
  if (report.empty()) return std::nullopt;
  // By Bluetooth it sends a short report until some program asks for the full one.
  std::size_t at = 0;
  if (report[0] == 0x01 && report.size() == kUsbSize)
    at = 8;
  else if (report[0] == 0x01 && report.size() == kBluetoothSize)
    at = 5;
  else if (report[0] == 0x31 && report.size() == kBluetoothSize)
    at = 9;
  else
    return std::nullopt;

  // The d-pad is a direction, clockwise from up; 8 is none.
  constexpr std::uint32_t u = bit(Button::up), d = bit(Button::down), l = bit(Button::left),
                          r = bit(Button::right);
  constexpr std::uint32_t kPad[16]{u, u | r, r, r | d, d, d | l, l, l | u};
  constexpr std::uint8_t kCross = 0x20, kCircle = 0x40;
  std::uint32_t down = kPad[report[at] & 0x0F];
  if (report[at] & kCross) down |= bit(Button::select);
  if (report[at] & kCircle) down |= bit(Button::back);
  return down;
}

DualSensePad::DualSensePad(HANDLE file, std::size_t reportSize, std::uint64_t nowMs)
    : file_(file), report_(reportSize), openedAt_(nowMs) {}

DualSensePad::~DualSensePad() {
  if (pending_) {
    // Windows writes into report_ until the read is really over.
    DWORD n = 0;
    CancelIoEx(file_, &io_);
    GetOverlappedResult(file_, &io_, &n, TRUE);
  }
  CloseHandle(file_);
}

bool DualSensePad::read(std::uint64_t nowMs) {
  // Windows keeps the last 32 reports; the limit is only there to never hang.
  for (int i = 0; i < 100; ++i) {
    if (!pending_) {
      io_ = {};
      if (!ReadFile(file_, report_.data(), static_cast<DWORD>(report_.size()), nullptr, &io_) &&
          GetLastError() != ERROR_IO_PENDING)
        return false;
      pending_ = true;
    }
    DWORD n = 0;
    if (!GetOverlappedResult(file_, &io_, &n, FALSE)) {
      if (GetLastError() == ERROR_IO_INCOMPLETE) return true;
      pending_ = false;
      return false;
    }
    pending_ = false;
    if (n) take(nowMs);
  }
  return true;
}

void DualSensePad::take(std::uint64_t nowMs) {
  const auto now = dualSenseButtons(report_);
  if (!now) {
    if (!std::exchange(oddLogged_, true)) {
      char b[96];
      std::snprintf(b, sizeof b, "DualSense: unknown report 0x%02X of %zu bytes", report_[0],
                    report_.size());
      logLine(b);
    }
    return;
  }
  if (!known_) {
    known_ = true;
    // The press that opened the app is still down in the first report. One that comes much later
    // is from a controller that only reports changes, so that press is new.
    constexpr std::uint64_t kFirstMs = 500;
    if (nowMs - openedAt_ < kFirstMs) before_ = *now;
    logLine("DualSense: buttons are coming in");
  }
  before_ &= *now;
  down_ = *now & ~before_;
}

std::uint32_t DualSenses::down(std::uint64_t nowMs) {
  if (pads_.empty() && nowMs >= lookAt_) look(nowMs);
  std::erase_if(pads_, [&](const auto& pad) {
    if (pad->read(nowMs)) return false;
    sayOnce("DualSense disconnected");
    return true;
  });
  std::uint32_t down = 0;
  for (const auto& pad : pads_) down |= pad->down();
  return down;
}

void DualSenses::close() {
  pads_.clear();
  lookAt_ = 0;
}

void DualSenses::look(std::uint64_t nowMs) {
  constexpr std::uint64_t kLookAgainMs = 3000;
  lookAt_ = nowMs + kLookAgainMs;
  const auto names = candidates();
  if (names.empty()) return sayOnce("no DualSense found");
  for (const std::wstring& name : names) {
    const HANDLE file =
        CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                    OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      sayOnce("DualSense found, but it cannot be opened: error " + std::to_string(GetLastError()));
      continue;
    }
    const std::size_t size = reportSize(file);
    if (!size) {
      CloseHandle(file);
      sayOnce("DualSense found, but not its buttons");
      continue;
    }
    pads_.push_back(std::make_unique<DualSensePad>(file, size, nowMs));
    sayOnce(size == kUsbSize ? "DualSense connected by USB" : "DualSense connected by Bluetooth");
  }
}

void DualSenses::sayOnce(const std::string& s) {
  if (s != said_) logLine(s);
  said_ = s;
}
