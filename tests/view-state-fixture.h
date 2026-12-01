// Explorer's saved folder view state lives in the user's classes hive, which
// a test must not write. Enabled on a thread, SHGetViewStatePropertyBag
// returns private in-memory bags holding values in the registry types
// Explorer uses; otherwise the real (read-only here) API answers.
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <map>
#include <memory>
#include <string>
namespace ViewStateFixture {
using Values = std::map<std::wstring, VARIANT>;
struct Store {
    std::map<std::wstring, Values> bags; // "<pidl bytes as hex>|<bag name>"
    ~Store() { for (auto& [name, values] : bags) for (auto& [value, data] : values) VariantClear(&data); }
};
inline thread_local Store* store = nullptr;
inline std::wstring Key(PCIDLIST_ABSOLUTE folder, PCWSTR name) {
    std::wstring key;
    const UINT size = folder ? ILGetSize(folder) : 0;
    const auto* bytes = reinterpret_cast<const BYTE*>(folder);
    for (UINT i = 0; i < size; ++i) { wchar_t hex[3]; swprintf_s(hex, L"%02X", bytes[i]); key += hex; }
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
    // As Explorer's registry bag: a missing value fails; values keep their stored type.
    HRESULT STDMETHODCALLTYPE Read(LPCOLESTR name, VARIANT* value, IErrorLog*) override {
        const auto found = values_.find(name);
        if (found == values_.end()) return E_FAIL;
        VariantInit(value);
        return VariantCopy(value, &found->second);
    }
    HRESULT STDMETHODCALLTYPE Write(LPCOLESTR name, VARIANT* value) override {
        auto& slot = values_[name];
        VariantClear(&slot);
        return VariantCopy(&slot, value);
    }
};
inline HRESULT WINAPI Open(PCIDLIST_ABSOLUTE folder, PCWSTR name, DWORD flags, REFIID iid, void** out) {
    if (!store) return ::SHGetViewStatePropertyBag(folder, name, flags, iid, out);
    *out = nullptr;
    auto* bag = new Bag(store->bags[Key(folder, name)]);
    const HRESULT hr = bag->QueryInterface(iid, out);
    bag->Release();
    return hr;
}
struct Session {
    Store data;
    Store* previous = store;
    Session() { store = &data; }
    ~Session() { store = previous; }
    // Values exactly as Explorer stores them in a folder's bag.
    void Set(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, const VARIANT& value) {
        auto& slot = data.bags[Key(folder, bag)][name];
        VariantClear(&slot); VariantCopy(&slot, const_cast<VARIANT*>(&value));
    }
    void Bytes(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, const std::vector<BYTE>& bytes) {
        VARIANT value{}; value.vt = VT_ARRAY | VT_UI1;
        value.parray = SafeArrayCreateVector(VT_UI1, 0, ULONG(bytes.size()));
        if (value.parray && !bytes.empty()) {
            void* data = nullptr; SafeArrayAccessData(value.parray, &data);
            memcpy(data, bytes.data(), bytes.size()); SafeArrayUnaccessData(value.parray);
        }
        Set(folder, bag, name, value); VariantClear(&value);
    }
    void Text(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, PCWSTR text) {
        VARIANT value{}; value.vt = VT_BSTR; value.bstrVal = SysAllocString(text);
        Set(folder, bag, name, value); VariantClear(&value);
    }
    void Number(PCIDLIST_ABSOLUTE folder, PCWSTR bag, PCWSTR name, DWORD number) {
        VARIANT value{}; value.vt = VT_UI4; value.ulVal = number;
        Set(folder, bag, name, value);
    }
};
}
#define SHGetViewStatePropertyBag ViewStateFixture::Open
