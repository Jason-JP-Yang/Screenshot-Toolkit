#include "sstk/setup/access.h"

#include <ole2.h>
#include <uiautomation.h>

#include <utility>

namespace sstk {

// A provider's IUnknown, counted.
template <typename Self>
class CountedProvider {
 public:
  ULONG AddRefImpl() { return static_cast<ULONG>(InterlockedIncrement(&count_)); }
  ULONG ReleaseImpl() {
    const LONG left = InterlockedDecrement(&count_);
    if (left == 0) delete static_cast<Self*>(this);
    return static_cast<ULONG>(left);
  }

 private:
  LONG count_ = 1;
};

namespace {

// From newer SDKs: a heading's level, which screen readers go from heading to heading by.
constexpr PROPERTYID kHeadingLevelProperty = 30173;
constexpr int kHeadingLevelNone = 80050;

VARIANT Text(const std::wstring& text) {
  VARIANT value;
  VariantInit(&value);
  value.vt = VT_BSTR;
  value.bstrVal = SysAllocStringLen(text.c_str(), static_cast<UINT>(text.size()));
  return value;
}

VARIANT Number(int number) {
  VARIANT value;
  VariantInit(&value);
  value.vt = VT_I4;
  value.lVal = number;
  return value;
}

VARIANT Flag(bool flag) {
  VARIANT value;
  VariantInit(&value);
  value.vt = VT_BOOL;
  value.boolVal = flag ? VARIANT_TRUE : VARIANT_FALSE;
  return value;
}

}  // namespace

// The window: its host gives it its name and place, and the text is its children.
struct TextAccess::Root final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment,
                                public IRawElementProviderFragmentRoot,
                                public CountedProvider<TextAccess::Root> {
  Root(HWND owner, Source lines) : window(owner), source(std::move(lines)) {}

  HWND window;
  Source source;
  bool connected = true;

  std::vector<ReadableText> Lines() const { return connected && source ? source() : std::vector<ReadableText>{}; }
  IRawElementProviderFragment* Item(int index);

  // IUnknown.
  IFACEMETHODIMP QueryInterface(REFIID id, void** out) override {
    if (out == nullptr) return E_POINTER;
    if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) {
      *out = static_cast<IRawElementProviderSimple*>(this);
    } else if (id == __uuidof(IRawElementProviderFragment)) {
      *out = static_cast<IRawElementProviderFragment*>(this);
    } else if (id == __uuidof(IRawElementProviderFragmentRoot)) {
      *out = static_cast<IRawElementProviderFragmentRoot*>(this);
    } else {
      *out = nullptr;
      return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
  }
  IFACEMETHODIMP_(ULONG) AddRef() override { return AddRefImpl(); }
  IFACEMETHODIMP_(ULONG) Release() override { return ReleaseImpl(); }

  // IRawElementProviderSimple.
  IFACEMETHODIMP get_ProviderOptions(ProviderOptions* options) override {
    *options = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
    return S_OK;
  }
  IFACEMETHODIMP GetPatternProvider(PATTERNID, IUnknown** out) override {
    *out = nullptr;
    return S_OK;
  }
  IFACEMETHODIMP GetPropertyValue(PROPERTYID, VARIANT* value) override {
    VariantInit(value);
    return S_OK;
  }
  IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override {
    if (!connected) {
      *out = nullptr;
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    return UiaHostProviderFromHwnd(window, out);
  }

  // IRawElementProviderFragment.
  IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** out) override {
    *out = nullptr;
    if (direction != NavigateDirection_FirstChild && direction != NavigateDirection_LastChild) return S_OK;
    const int count = static_cast<int>(Lines().size());
    if (count > 0) *out = Item(direction == NavigateDirection_FirstChild ? 0 : count - 1);
    return S_OK;
  }
  IFACEMETHODIMP GetRuntimeId(SAFEARRAY** out) override {
    *out = nullptr;
    return S_OK;
  }
  IFACEMETHODIMP get_BoundingRectangle(UiaRect* rect) override {
    *rect = UiaRect{};
    return S_OK;
  }
  IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** out) override {
    *out = nullptr;
    return S_OK;
  }
  IFACEMETHODIMP SetFocus() override { return S_OK; }
  IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** out) override {
    *out = this;
    AddRef();
    return S_OK;
  }

  // IRawElementProviderFragmentRoot.
  IFACEMETHODIMP ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** out) override {
    *out = nullptr;
    POINT point{static_cast<LONG>(x), static_cast<LONG>(y)};
    if (!connected || !ScreenToClient(window, &point)) return S_OK;
    const std::vector<ReadableText> lines = Lines();
    for (size_t i = 0; i < lines.size(); ++i) {
      if (!lines[i].offscreen && PtInRect(&lines[i].rect, point)) {
        *out = Item(static_cast<int>(i));
        return S_OK;
      }
    }
    *out = this;
    AddRef();
    return S_OK;
  }
  IFACEMETHODIMP GetFocus(IRawElementProviderFragment** out) override {
    *out = nullptr;
    return S_OK;
  }
};

namespace {

// One piece of text, as it was when it was found: it is gone once the window shows something else in its place.
class Line final : public IRawElementProviderSimple, public IRawElementProviderFragment, public CountedProvider<Line> {
 public:
  Line(TextAccess::Root* root, int index, std::wstring text) : root_(root), index_(index), text_(std::move(text)) { root_->AddRef(); }
  ~Line() { root_->Release(); }

  // IUnknown.
  IFACEMETHODIMP QueryInterface(REFIID id, void** out) override {
    if (out == nullptr) return E_POINTER;
    if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) {
      *out = static_cast<IRawElementProviderSimple*>(this);
    } else if (id == __uuidof(IRawElementProviderFragment)) {
      *out = static_cast<IRawElementProviderFragment*>(this);
    } else {
      *out = nullptr;
      return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
  }
  IFACEMETHODIMP_(ULONG) AddRef() override { return AddRefImpl(); }
  IFACEMETHODIMP_(ULONG) Release() override { return ReleaseImpl(); }

  // IRawElementProviderSimple.
  IFACEMETHODIMP get_ProviderOptions(ProviderOptions* options) override {
    *options = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
    return S_OK;
  }
  IFACEMETHODIMP GetPatternProvider(PATTERNID, IUnknown** out) override {
    *out = nullptr;
    return S_OK;
  }
  IFACEMETHODIMP GetPropertyValue(PROPERTYID property, VARIANT* value) override {
    VariantInit(value);
    ReadableText line;
    if (!Current(&line)) return UIA_E_ELEMENTNOTAVAILABLE;
    switch (property) {
      case UIA_ControlTypePropertyId: *value = Number(UIA_TextControlTypeId); break;
      case UIA_NamePropertyId: *value = Text(line.text); break;
      case UIA_IsControlElementPropertyId:
      case UIA_IsContentElementPropertyId: *value = Flag(true); break;
      case UIA_IsKeyboardFocusablePropertyId:
      case UIA_HasKeyboardFocusPropertyId: *value = Flag(false); break;
      case UIA_IsOffscreenPropertyId: *value = Flag(line.offscreen); break;
      case kHeadingLevelProperty: *value = Number(kHeadingLevelNone + line.heading); break;
      default: break;
    }
    return S_OK;
  }
  IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override {
    *out = nullptr;
    return S_OK;
  }

  // IRawElementProviderFragment.
  IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** out) override {
    *out = nullptr;
    if (!Current(nullptr)) return UIA_E_ELEMENTNOTAVAILABLE;
    switch (direction) {
      case NavigateDirection_Parent:
        *out = root_;
        root_->AddRef();
        break;
      case NavigateDirection_NextSibling:
        if (index_ + 1 < static_cast<int>(root_->Lines().size())) *out = root_->Item(index_ + 1);
        break;
      case NavigateDirection_PreviousSibling:
        if (index_ > 0) *out = root_->Item(index_ - 1);
        break;
      default:
        break;
    }
    return S_OK;
  }
  IFACEMETHODIMP GetRuntimeId(SAFEARRAY** out) override {
    // Told apart by the text too, so that a new page's line is not taken for the old one's at the same index.
    const int id[] = {UiaAppendRuntimeId, index_, static_cast<int>(std::hash<std::wstring>{}(text_) & 0x7FFFFFFF)};
    *out = SafeArrayCreateVector(VT_I4, 0, ARRAYSIZE(id));
    if (*out == nullptr) return E_OUTOFMEMORY;
    for (LONG i = 0; i < static_cast<LONG>(ARRAYSIZE(id)); ++i) SafeArrayPutElement(*out, &i, const_cast<int*>(&id[i]));
    return S_OK;
  }
  IFACEMETHODIMP get_BoundingRectangle(UiaRect* rect) override {
    *rect = UiaRect{};
    ReadableText line;
    if (!Current(&line)) return UIA_E_ELEMENTNOTAVAILABLE;
    if (line.offscreen) return S_OK;
    POINT corner{line.rect.left, line.rect.top};
    ClientToScreen(root_->window, &corner);
    *rect = UiaRect{static_cast<double>(corner.x), static_cast<double>(corner.y), static_cast<double>(line.rect.right - line.rect.left),
                    static_cast<double>(line.rect.bottom - line.rect.top)};
    return S_OK;
  }
  IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** out) override {
    *out = nullptr;
    return S_OK;
  }
  IFACEMETHODIMP SetFocus() override { return S_OK; }
  IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** out) override {
    *out = root_;
    root_->AddRef();
    return S_OK;
  }

 private:
  bool Current(ReadableText* found) const {
    const std::vector<ReadableText> lines = root_->Lines();
    if (index_ >= static_cast<int>(lines.size()) || lines[static_cast<size_t>(index_)].text != text_) return false;
    if (found != nullptr) *found = lines[static_cast<size_t>(index_)];
    return true;
  }

  TextAccess::Root* root_;
  int index_;
  std::wstring text_;
};

}  // namespace

IRawElementProviderFragment* TextAccess::Root::Item(int index) {
  const std::vector<ReadableText> lines = Lines();
  if (index < 0 || index >= static_cast<int>(lines.size())) return nullptr;
  return new Line(this, index, lines[static_cast<size_t>(index)].text);
}

TextAccess::TextAccess(HWND window, Source source) : root_(new Root(window, std::move(source))) {}

TextAccess::~TextAccess() {
  Disconnect();
  root_->Release();
}

LRESULT TextAccess::OnGetObject(WPARAM wparam, LPARAM lparam) {
  if (!root_->connected || static_cast<long>(lparam) != static_cast<long>(UiaRootObjectId)) return 0;
  return UiaReturnRawElementProvider(root_->window, wparam, lparam, root_);
}

void TextAccess::Disconnect() {
  if (!root_->connected) return;
  root_->connected = false;
  UiaReturnRawElementProvider(root_->window, 0, 0, nullptr);
  UiaDisconnectProvider(root_);
}

}  // namespace sstk
