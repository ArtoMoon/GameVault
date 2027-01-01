#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <WebView2.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "api.hpp"
#include "json.hpp"
#include "store.hpp"

using json = nlohmann::json;

static std::string load_embedded_resource(HINSTANCE hInst, int id) {
    HRSRC res = FindResourceW(hInst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!res) return "";
    HGLOBAL mem = LoadResource(hInst, res);
    if (!mem) return "";
    DWORD sz = SizeofResource(hInst, res);
    const char* ptr = static_cast<const char*>(LockResource(mem));
    return (ptr && sz > 0) ? std::string(ptr, sz) : std::string();
}

static std::string load_embedded_html(HINSTANCE hInst) {
    auto s = load_embedded_resource(hInst, 2);
    return s.empty() ? "<html><body style='background:#0a0b0f;color:#fff'>UI resource missing</body></html>" : s;
}

static std::string base64_encode(const std::string& in) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    int val = 0, valb = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(T[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(T[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

static json build_rank_icons_json(HINSTANCE hInst) {
    static const std::pair<const char*, int> tiers[] = {
        {"iron", 101}, {"bronze", 102}, {"silver", 103}, {"gold", 104}, {"platinum", 105},
        {"emerald", 106}, {"diamond", 107}, {"master", 108}, {"grandmaster", 109}, {"challenger", 110}
    };
    json out = json::object();
    for (const auto& [name, id] : tiers) {
        auto bytes = load_embedded_resource(hInst, id);
        if (!bytes.empty()) {
            out[name] = "data:image/png;base64," + base64_encode(bytes);
        }
    }
    return out;
}

static constexpr UINT WM_APP_POST_JSON = WM_APP + 1;

// Minimal zero-dependency COM handler template for WebView2 callbacks
template <typename Interface, typename Fn>
class CallbackImpl : public Interface {
    std::atomic<ULONG> ref_{1};
    Fn fn_;
public:
    explicit CallbackImpl(Fn fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    template <typename... Args>
    HRESULT invoke_impl(Args&&... args) {
        return fn_(std::forward<Args>(args)...);
    }
};

class EnvHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn_;
public:
    explicit EnvHandler(std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Environment* env) override { return fn_(hr, env); }
};

class CtrlHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn_;
public:
    explicit CtrlHandler(std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Controller* ctrl) override { return fn_(hr, ctrl); }
};

class MsgHandler : public ICoreWebView2WebMessageReceivedEventHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn_;
public:
    explicit MsgHandler(std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* wv, ICoreWebView2WebMessageReceivedEventArgs* args) override { return fn_(wv, args); }
};

static HINSTANCE g_hinst = nullptr;
static HWND g_hwnd = nullptr;
static ICoreWebView2Controller* g_controller = nullptr;
static ICoreWebView2* g_webview = nullptr;
static gv::JsonStore* g_store = nullptr;
static std::mutex g_store_mtx;

static bool copy_to_clipboard(HWND hwnd, const std::string& utf8) {
    std::wstring wide = gv::to_wide(utf8);
    if (!OpenClipboard(hwnd)) return false;
    EmptyClipboard();
    size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(hMem);
    if (ptr) {
        memcpy(ptr, wide.c_str(), bytes);
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    } else {
        GlobalFree(hMem);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

static void post_json_to_ui(const json& j) {
    if (!g_hwnd) return;
    auto* s = new std::string(j.dump());
    PostMessageW(g_hwnd, WM_APP_POST_JSON, 0, reinterpret_cast<LPARAM>(s));
}

static void handle_message(const std::string& raw_json) {
    auto req = json::parse(raw_json, nullptr, false);
    if (!req.is_object()) return;

    int id = req.value("id", 0);
    std::string action = req.value("action", "");
    json payload = req.value("payload", json::object());

    auto reply_ok = [id](const json& data) {
        post_json_to_ui(json{{"id", id}, {"ok", true}, {"data", data}});
    };
    auto reply_err = [id](const std::string& err) {
        post_json_to_ui(json{{"id", id}, {"ok", false}, {"error", err}});
    };

    if (action == "get_state") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        reply_ok(g_store->get_state());
    } else if (action == "get_rank_icons") {
        static json cached_icons = build_rank_icons_json(g_hinst);
        reply_ok(cached_icons);
    } else if (action == "upsert_account") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        json saved = g_store->upsert_account(payload);
        reply_ok(json{{"account", saved}, {"state", g_store->get_state()}});
    } else if (action == "delete_account") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        g_store->delete_account(payload.value("id", ""));
        reply_ok(g_store->get_state());
    } else if (action == "add_category") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        g_store->add_category(payload.value("name", ""));
        reply_ok(g_store->get_state());
    } else if (action == "delete_category") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        g_store->delete_category(payload.value("id", ""));
        reply_ok(g_store->get_state());
    } else if (action == "add_platform") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        g_store->add_platform(payload.value("name", ""), payload.value("color", "#6366f1"));
        reply_ok(g_store->get_state());
    } else if (action == "delete_platform") {
        std::lock_guard<std::mutex> lk(g_store_mtx);
        g_store->delete_platform(payload.value("id", ""));
        reply_ok(g_store->get_state());
    } else if (action == "open_data_dir") {
        auto dir = g_store->dir().wstring();
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        reply_ok(json{});
    } else if (action == "open_url") {
        auto url = gv::to_wide(payload.value("url", ""));
        if (!url.empty()) ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        reply_ok(json{});
    } else if (action == "copy_text") {
        std::string txt = payload.value("text", "");
        if (copy_to_clipboard(g_hwnd, txt)) reply_ok(json{{"copied", true}});
        else reply_err("Panoya kopyalanamadı.");
    } else if (action == "verify_save_api_key") {
        std::string key = payload.value("key", "");
        std::thread([key, reply_ok, reply_err]() {
            auto [ok, msg] = gv::verify_riot_key(key);
            if (!ok) {
                reply_err(msg);
                return;
            }
            std::lock_guard<std::mutex> lk(g_store_mtx);
            g_store->set_setting("RIOT_API_KEY", key);
            reply_ok(g_store->get_state());
        }).detach();
    } else if (action == "sync_account") {
        std::string acc_id = payload.value("id", "");
        std::thread([acc_id, reply_ok, reply_err]() {
            json acc;
            std::string key;
            {
                std::lock_guard<std::mutex> lk(g_store_mtx);
                acc = g_store->find_account(acc_id);
                key = g_store->get_setting("RIOT_API_KEY");
            }
            if (!acc.is_object()) { reply_err("Hesap bulunamadı."); return; }
            std::string game = gv::to_lower(acc.value("game", ""));
            auto [ok, msg] = (game == "albion")
                ? gv::sync_albion_account(acc)
                : gv::sync_riot_account(acc, key, true);
            if (!ok) { reply_err(msg); return; }
            std::lock_guard<std::mutex> lk(g_store_mtx);
            g_store->upsert_account(acc);
            reply_ok(g_store->get_state());
        }).detach();
    } else if (action == "sync_all") {
        std::thread([reply_ok]() {
            json accounts;
            std::string key;
            {
                std::lock_guard<std::mutex> lk(g_store_mtx);
                auto st = g_store->get_state();
                accounts = st["accounts"];
                key = st.value("apiKey", "");
            }
            int updated = 0, errors = 0;
            for (auto& acc : accounts) {
                std::string g = gv::to_lower(acc.value("game", ""));
                if (g != "" && g != "lol" && g != "albion") continue;
                auto [ok, _] = (g == "albion")
                    ? gv::sync_albion_account(acc)
                    : gv::sync_riot_account(acc, key, false);
                if (ok) {
                    updated++;
                    std::lock_guard<std::mutex> lk(g_store_mtx);
                    g_store->upsert_account(acc);
                } else {
                    errors++;
                }
                Sleep(200);
            }
            std::lock_guard<std::mutex> lk(g_store_mtx);
            reply_ok(json{{"updated", updated}, {"errors", errors}, {"state", g_store->get_state()}});
        }).detach();
    } else {
        reply_err("Bilinmeyen işlem: " + action);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (g_controller) {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            g_controller->put_Bounds(rc);
        }
        return 0;
    case WM_APP_POST_JSON: {
        auto* s = reinterpret_cast<std::string*>(lp);
        if (s) {
            if (g_webview) {
                std::wstring ws = gv::to_wide(*s);
                g_webview->PostWebMessageAsJson(ws.c_str());
            }
            delete s;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_hinst = hInst;

    gv::JsonStore store;
    g_store = &store;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(10, 11, 15));
    wc.lpszClassName = L"GameVaultCppWindow";
    RegisterClassExW(&wc);

    int w = 1280, h = 800;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    g_hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"GameVault",
        WS_OVERLAPPEDWINDOW, sx, sy, w, h,
        nullptr, nullptr, hInst, nullptr
    );

    // Windows 11 native dark titlebar
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    COLORREF caption = RGB(13, 14, 19);
    DwmSetWindowAttribute(g_hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));

    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    auto user_data = (store.dir() / L"webview2_cache").wstring();

    CreateCoreWebView2EnvironmentWithOptions(
        nullptr, user_data.c_str(), nullptr,
        new EnvHandler([](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env) return hr;
            env->CreateCoreWebView2Controller(
                g_hwnd,
                new CtrlHandler([](HRESULT hr2, ICoreWebView2Controller* ctrl) -> HRESULT {
                    if (FAILED(hr2) || !ctrl) return hr2;
                    g_controller = ctrl;
                    g_controller->AddRef();
                    g_controller->get_CoreWebView2(&g_webview);

                    ICoreWebView2Settings* settings = nullptr;
                    if (SUCCEEDED(g_webview->get_Settings(&settings)) && settings) {
                        settings->put_AreDefaultContextMenusEnabled(FALSE);
                        settings->put_IsStatusBarEnabled(FALSE);
                        settings->put_IsZoomControlEnabled(FALSE);
                        settings->Release();
                    }

                    RECT rc{};
                    GetClientRect(g_hwnd, &rc);
                    g_controller->put_Bounds(rc);

                    EventRegistrationToken tok{};
                    g_webview->add_WebMessageReceived(
                        new MsgHandler([](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                            LPWSTR raw = nullptr;
                            if (SUCCEEDED(args->get_WebMessageAsJson(&raw)) && raw) {
                                std::string s = gv::to_utf8(raw);
                                CoTaskMemFree(raw);
                                handle_message(s);
                            }
                            return S_OK;
                        }),
                        &tok
                    );

                    std::wstring html = gv::to_wide(load_embedded_html(g_hinst));
                    g_webview->NavigateToString(html.c_str());
                    return S_OK;
                })
            );
            return S_OK;
        })
    );

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_webview) g_webview->Release();
    if (g_controller) g_controller->Release();
    CoUninitialize();
    return 0;
}
