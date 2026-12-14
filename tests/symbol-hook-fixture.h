// Records the mod's Windhawk symbol lookups (WindhawkUtils::HookSymbols) and
// answers them as the test chooses. No symbol file is read and nothing is
// hooked in the test process.
#include <windhawk_utils.h>
#include <functional>
#include <string>
#include <vector>
namespace SymbolHookFixture {
struct Lookup {
    std::wstring module;                // The module's file name.
    std::vector<std::wstring> symbols;
    std::vector<std::pair<std::wstring,void**>> found; // The slots this lookup filled.
};
inline std::vector<Lookup>* lookups=nullptr; // Recording while set.
// The address a module has for a symbol (null: it has none).
inline std::function<void*(const std::wstring& module,const std::wstring& symbol)> resolve;
}
namespace WindhawkUtils {
inline bool HookSymbolsFixture(HMODULE module,const SYMBOL_HOOK* hooks,size_t count,
                               const WH_HOOK_SYMBOLS_OPTIONS* options=nullptr) {
    if(!SymbolHookFixture::lookups) return HookSymbols(module,hooks,count,options);
    // The layout Windhawk's engine reads (WH_SYMBOL_HOOK in windhawk_api.h).
    struct Text { const wchar_t* string; size_t length; };
    struct Entry { const Text* symbols; size_t symbolsCount; void** pOriginalFunction; void* hookFunction; bool optional; };
    static_assert(sizeof(SYMBOL_HOOK)==sizeof(Entry));
    const auto* entries=reinterpret_cast<const Entry*>(hooks);
    wchar_t path[MAX_PATH]{}; GetModuleFileNameW(module,path,MAX_PATH);
    const wchar_t* leaf=wcsrchr(path,L'\\');
    SymbolHookFixture::Lookup lookup;
    lookup.module=leaf ? leaf+1 : path;
    for(auto& c:lookup.module) c=wchar_t(towlower(c));
    for(size_t i=0;i<count;++i) {
        const std::wstring symbol(entries[i].symbols[0].string,entries[i].symbols[0].length);
        lookup.symbols.push_back(symbol);
        void* address=SymbolHookFixture::resolve ? SymbolHookFixture::resolve(lookup.module,symbol) : nullptr;
        if(address && entries[i].pOriginalFunction) {
            *entries[i].pOriginalFunction=address;
            lookup.found.emplace_back(symbol,entries[i].pOriginalFunction);
        }
    }
    SymbolHookFixture::lookups->push_back(std::move(lookup));
    return true;
}
}
#define HookSymbols HookSymbolsFixture
