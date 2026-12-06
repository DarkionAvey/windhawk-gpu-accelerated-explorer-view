// Explorer's saved folder view state lives in the user's classes hive, which
// a test must not write. While a Session is open, SHGetViewStatePropertyBag
// returns private in-memory bags (on every thread: the mod saves a column's
// arrangement on the tab's names lane); otherwise the real (read-only here)
// API answers.
//
// The bags convert values as the real view-state bag does (measured at 1.1.34
// on a private folder): a VT_UNKNOWN IStream is stored as REG_BINARY and is
// read back as a new IStream over the same bytes; a VT_UI1 array is stored as
// REG_SZ and is read back as a VT_BSTR, which is how Explorer's Sort was lost.
// Bags are keyed by the folder's parsing name: two identities of one folder
// open one bag, as they do in Explorer.
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace ViewStateFixture {
struct Value {
    VARIANT data{};               // Anything but binary, in its stored type.
    std::vector<BYTE> binary;     // REG_BINARY.
    bool isBinary = false;
};
using Values = std::map<std::wstring, Value>;
struct Store {
    std::map<std::wstring, Values> bags; // "<folder parsing name>|<bag name>"
    std::vector<DWORD> writers;          // The thread of each Write.
    ~Store() { for (auto& [name, values] : bags) for (auto& [key, value] : values) VariantClear(&value.data); }
};
inline Store* store = nullptr;
inline std::mutex lock;
inline std::wstring Key(PCIDLIST_ABSOLUTE folder, PCWSTR name) {
    std::wstring key;
    PWSTR parsing = nullptr;
    if (folder && SUCCEEDED(SHGetNameFromIDList(folder, SIGDN_DESKTOPABSOLUTEPARSING, &parsing)) && parsing) {
        key = parsing;
        CharLowerBuffW(key.data(), DWORD(key.size()));
    }
    CoTaskMemFree(parsing);
    return key + L"|" + (name ? name : L"");
}
class Bag final : public IPropertyBag {
    LONG refs_ = 1;
    Values& values_;
public:
    explicit Bag(Values& values) : values_(values) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IPropertyBag) return E_NOINTERFACE;
        *out = static_cast<IPropertyBag*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override { const LONG left = InterlockedDecrement(&refs_); if (!left) delete this; return ULONG(left); }
    // As Explorer's registry bag: a missing value fails.
    HRESULT STDMETHODCALLTYPE Read(LPCOLESTR name, VARIANT* value, IErrorLog*) override {
        std::lock_guard guard(lock);
        const auto found = values_.find(name);
        if (found == values_.end()) return E_FAIL;
        VariantInit(value);
        if (!found->second.isBinary) return VariantCopy(value, &found->second.data);
        IStream* stream = SHCreateMemStream(found->second.binary.data(), UINT(found->second.binary.size()));
        if (!stream) return E_OUTOFMEMORY;
        value->vt = VT_UNKNOWN; value->punkVal = stream;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(LPCOLESTR name, VARIANT* value) override {
        std::lock_guard guard(lock);
        if (store) store->writers.push_back(GetCurrentThreadId());
        Value next;
        if (value->vt == VT_UNKNOWN && value->punkVal) {
            IStream* stream = nullptr;
            if (FAILED(value->punkVal->QueryInterface(IID_PPV_ARGS(&stream)))) return E_INVALIDARG;
            STATSTG stat{}; const LARGE_INTEGER start{};
            HRESULT hr = stream->Stat(&stat, STATFLAG_NONAME);
            if (SUCCEEDED(hr)) hr = stream->Seek(start, STREAM_SEEK_SET, nullptr);
            next.binary.resize(size_t(stat.cbSize.QuadPart));
            ULONG read = 0;
            if (SUCCEEDED(hr) && !next.binary.empty()) hr = stream->Read(next.binary.data(), ULONG(next.binary.size()), &read);
            stream->Release();
            if (FAILED(hr) || read != next.binary.size()) return E_FAIL;
            next.isBinary = true;
        } else if (value->vt == (VT_ARRAY | VT_UI1)) {
            // REG_SZ: not the bytes. Read back as a string Explorer cannot use.
            next.data.vt = VT_BSTR; next.data.bstrVal = SysAllocString(L"");
        } else if (FAILED(VariantCopy(&next.data, value))) return E_FAIL;
        auto& slot = values_[name];
        VariantClear(&slot.data);
        slot = std::move(next);
        return S_OK;
    }
};
inline HRESULT WINAPI Open(PCIDLIST_ABSOLUTE folder, PCWSTR name, DWORD flags, REFIID iid, void** out) {
    Values* values = nullptr;
    {
        std::lock_guard guard(lock);
        if (store) values = &store->bags[Key(folder, name)];
    }
    if (!values) return ::SHGetViewStatePropertyBag(folder, name, flags, iid, out);
    *out = nullptr;
    auto* bag = new Bag(*values);
    const HRESULT hr = bag->QueryInterface(iid, out);
    bag->Release();
    return hr;
}
struct Session {
    Store data;
    Store* previous = nullptr;
    Session() { std::lock_guard guard(lock); previous = store; store = &data; }
    ~Session() { std::lock_guard guard(lock); store = previous; }
    // Values exactly as Explorer stores them in a folder's bag.
    void Set(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, const VARIANT& value) {
        std::lock_guard guard(lock);
        auto& slot = data.bags[Key(folder, bag)][name];
        VariantClear(&slot.data); slot.isBinary = false; slot.binary.clear();
        VariantCopy(&slot.data, const_cast<VARIANT*>(&value));
    }
    // REG_BINARY, as Explorer writes Sort.
    void Bytes(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, const std::vector<BYTE>& bytes) {
        std::lock_guard guard(lock);
        auto& slot = data.bags[Key(folder, bag)][name];
        VariantClear(&slot.data); slot.isBinary = true; slot.binary = bytes;
    }
    void Text(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, PCWSTR text) {
        VARIANT value{}; value.vt = VT_BSTR; value.bstrVal = SysAllocString(text);
        Set(folder, bag, name, value); VariantClear(&value);
    }
    void Number(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, DWORD number) {
        VARIANT value{}; value.vt = VT_UI4; value.ulVal = number;
        Set(folder, bag, name, value);
    }
    // What a folder's bag holds now: the binary bytes, or nothing.
    bool Binary(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, std::vector<BYTE>& bytes) {
        std::lock_guard guard(lock);
        const auto found = data.bags.find(Key(folder, bag));
        if (found == data.bags.end()) return false;
        const auto value = found->second.find(name);
        if (value == found->second.end() || !value->second.isBinary) return false;
        bytes = value->second.binary;
        return true;
    }
    bool Stored(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, VARIANT& out) {
        std::lock_guard guard(lock);
        VariantInit(&out);
        const auto found = data.bags.find(Key(folder, bag));
        if (found == data.bags.end()) return false;
        const auto value = found->second.find(name);
        if (value == found->second.end() || value->second.isBinary) return false;
        return SUCCEEDED(VariantCopy(&out, &value->second.data));
    }
    std::vector<DWORD> Writers() { std::lock_guard guard(lock); return data.writers; }
};
}
#define SHGetViewStatePropertyBag ViewStateFixture::Open
