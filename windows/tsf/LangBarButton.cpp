#include "LangBarButton.h"

#include <olectl.h>

#include <string>

#include "Globals.h"
#include "Settings.h"
#include "Updater.h"

namespace kaz {
namespace {

const GUID kGuidLbiInputMode = {0x2c77a81e, 0x41cc, 0x4178, {0xa3, 0xa7, 0x5f, 0x8a, 0x98, 0x75, 0x68, 0xe6}};
constexpr DWORD kSinkCookie = 1;

enum MenuId : UINT { kCorrectTypos = 1, kUpdate, kVersion };

void addItem(ITfMenu* menu, UINT id, DWORD flags, const std::wstring& text) {
    menu->AddMenuItem(id, flags, nullptr, nullptr, text.c_str(), ULONG(text.size()), nullptr);
}

}

LangBarButton::LangBarButton() { InterlockedIncrement(&g_objects); }

LangBarButton::~LangBarButton() {
    if (sink_) sink_->Release();
    InterlockedDecrement(&g_objects);
}

STDMETHODIMP LangBarButton::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    if (riid == IID_IUnknown || riid == IID_ITfLangBarItem || riid == IID_ITfLangBarItemButton) {
        *ppv = static_cast<ITfLangBarItemButton*>(this);
    } else if (riid == IID_ITfSource) {
        *ppv = static_cast<ITfSource*>(this);
    } else {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) LangBarButton::AddRef() { return InterlockedIncrement(&ref_); }

STDMETHODIMP_(ULONG) LangBarButton::Release() {
    ULONG n = InterlockedDecrement(&ref_);
    if (n == 0) delete this;
    return n;
}

STDMETHODIMP LangBarButton::GetInfo(TF_LANGBARITEMINFO* info) {
    if (!info) return E_INVALIDARG;
    info->clsidService = CLSID_KazType;
    info->guidItem = kGuidLbiInputMode;
    info->dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
    info->ulSort = 0;
    lstrcpynW(info->szDescription, L"KazType", TF_LBI_DESC_MAXLEN);
    return S_OK;
}

STDMETHODIMP LangBarButton::GetStatus(DWORD* status) {
    if (!status) return E_INVALIDARG;
    *status = 0;
    return S_OK;
}

STDMETHODIMP LangBarButton::GetTooltipString(BSTR* tooltip) {
    if (!tooltip) return E_INVALIDARG;
    *tooltip = SysAllocString(L"KazType");
    return *tooltip ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP LangBarButton::InitMenu(ITfMenu* menu) {
    if (!menu) return E_INVALIDARG;
    addItem(menu, kCorrectTypos, settings::correctTypos() ? TF_LBMENUF_CHECKED : 0, L"Correct Typos");
    addItem(menu, 0, TF_LBMENUF_SEPARATOR, L"");

    auto s = updater::state();
    std::wstring current = updater::currentVersion();
    switch (s.status) {
    case updater::Status::Idle:
    case updater::Status::Failed: addItem(menu, kUpdate, 0, L"Check for Updates"); break;
    case updater::Status::Checking: addItem(menu, kUpdate, TF_LBMENUF_GRAYED, L"Checking for Updates…"); break;
    case updater::Status::UpToDate:
        addItem(menu, kUpdate, TF_LBMENUF_GRAYED, L"KazType " + current + L" Is Up to Date");
        break;
    case updater::Status::Available: addItem(menu, kUpdate, 0, L"Install KazType " + s.version + L"…"); break;
    case updater::Status::Downloading:
        addItem(menu, kUpdate, TF_LBMENUF_GRAYED, L"Downloading KazType " + s.version + L"…");
        break;
    }
    addItem(menu, kVersion, TF_LBMENUF_GRAYED, L"Version " + current);
    return S_OK;
}

STDMETHODIMP LangBarButton::OnMenuSelect(UINT id) {
    switch (id) {
    case kCorrectTypos: {
        bool on = !settings::correctTypos();
        settings::setCorrectTypos(on);
        if (on) {
            auto ref = sharedConverter();
            if (ref.converter) loadLexicon(*ref.converter);
        }
        break;
    }
    case kUpdate:
        if (updater::state().status == updater::Status::Available) {
            updater::install();
        } else {
            updater::check();
        }
        break;
    }
    return S_OK;
}

STDMETHODIMP LangBarButton::GetIcon(HICON* icon) {
    if (!icon) return E_INVALIDARG;
    int size = GetSystemMetrics(SM_CXSMICON);
    *icon = static_cast<HICON>(LoadImageW(g_module, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    return *icon ? S_OK : E_FAIL;
}

STDMETHODIMP LangBarButton::GetText(BSTR* text) {
    if (!text) return E_INVALIDARG;
    *text = SysAllocString(L"KazType");
    return *text ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP LangBarButton::AdviseSink(REFIID riid, IUnknown* unknown, DWORD* cookie) {
    if (!unknown || !cookie) return E_INVALIDARG;
    if (riid != IID_ITfLangBarItemSink) return CONNECT_E_CANNOTCONNECT;
    if (sink_) return CONNECT_E_ADVISELIMIT;
    if (FAILED(unknown->QueryInterface(IID_ITfLangBarItemSink, reinterpret_cast<void**>(&sink_)))) {
        sink_ = nullptr;
        return E_NOINTERFACE;
    }
    *cookie = kSinkCookie;
    return S_OK;
}

STDMETHODIMP LangBarButton::UnadviseSink(DWORD cookie) {
    if (cookie != kSinkCookie || !sink_) return CONNECT_E_NOCONNECTION;
    sink_->Release();
    sink_ = nullptr;
    return S_OK;
}

}
