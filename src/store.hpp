#pragma once

#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <random>
#include "json.hpp"

namespace gv {

using json = nlohmann::json;
namespace fs = std::filesystem;

inline std::string now_iso8601() {
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
    gmtime_s(&tm_utc, &t);
    std::ostringstream oss;
    oss << std::put_time(&tm_utc, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

inline std::string gen_uuid() {
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint32_t> dist(0, 15);
    const char* hex = "0123456789abcdef";
    std::string s = "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx";
    for (char& c : s) {
        if (c == 'x') c = hex[dist(gen)];
        else if (c == 'y') c = hex[(dist(gen) & 0x3) | 0x8];
    }
    return s;
}

class JsonStore {
public:
    JsonStore() {
        dir_ = get_appdata_dir();
        std::error_code ec;
        fs::create_directories(dir_, ec);
        path_ = dir_ / "gamevault.json";
        load();
    }

    static fs::path get_appdata_dir() {
        wchar_t* appdata = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) {
            fs::path p = fs::path(appdata) / L"GameVault";
            CoTaskMemFree(appdata);
            return p;
        }
        return fs::current_path() / ".data";
    }

    void load() {
        data_ = json{
            {"accounts", json::array()},
            {"platforms", json::array()},
            {"categories", json::array()},
            {"settings", json::array()}
        };
        if (fs::exists(path_)) {
            try {
                std::ifstream in(path_, std::ios::binary);
                json parsed = json::parse(in);
                if (parsed.is_object()) {
                    for (const char* k : {"accounts", "platforms", "categories", "settings"}) {
                        if (parsed.contains(k) && parsed[k].is_array()) {
                            data_[k] = parsed[k];
                        }
                    }
                }
            } catch (...) {}
        }
        seed_defaults();
    }

    bool save() {
        try {
            fs::path tmp = path_;
            tmp += L".tmp";
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                out << data_.dump(2);
            }
            std::error_code ec;
            fs::rename(tmp, path_, ec);
            if (ec) {
                fs::copy_file(tmp, path_, fs::copy_options::overwrite_existing, ec);
                fs::remove(tmp, ec);
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    json get_state() const {
        double size_kb = 0.0;
        std::error_code ec;
        if (fs::exists(path_, ec)) {
            size_kb = std::round((double)fs::file_size(path_, ec) / 1024.0 * 10.0) / 10.0;
        }
        size_t total = data_["accounts"].size() + data_["platforms"].size() +
                       data_["categories"].size() + data_["settings"].size();
        auto path_u8 = path_.u8string();
        std::string path_str(path_u8.begin(), path_u8.end());

        return json{
            {"accounts", data_["accounts"]},
            {"platforms", data_["platforms"]},
            {"categories", data_["categories"]},
            {"apiKey", get_setting("RIOT_API_KEY")},
            {"dbStats", {
                {"path", path_str},
                {"sizeKB", size_kb},
                {"totalRecords", total}
            }}
        };
    }

    std::string get_setting(const std::string& key) const {
        for (const auto& s : data_["settings"]) {
            if (s.value("key", "") == key) {
                return s.value("value", "");
            }
        }
        return "";
    }

    void set_setting(const std::string& key, const std::string& val) {
        std::string now = now_iso8601();
        for (auto& s : data_["settings"]) {
            if (s.value("key", "") == key) {
                s["value"] = val;
                s["updatedAt"] = now;
                save();
                return;
            }
        }
        data_["settings"].push_back(json{
            {"_id", "setting-" + key},
            {"key", key},
            {"value", val},
            {"updatedAt", now}
        });
        save();
    }

    json upsert_account(json acc) {
        std::string now = now_iso8601();
        if (!acc.contains("_id") || acc["_id"].get<std::string>().empty()) {
            acc["_id"] = gen_uuid();
            acc["createdAt"] = now;
        }
        acc["updatedAt"] = now;
        std::string id = acc["_id"].get<std::string>();

        auto& arr = data_["accounts"];
        for (auto& existing : arr) {
            if (existing.value("_id", "") == id) {
                for (auto it = acc.begin(); it != acc.end(); ++it) {
                    existing[it.key()] = it.value();
                }
                save();
                return existing;
            }
        }
        arr.insert(arr.begin(), acc);
        save();
        return acc;
    }

    void delete_account(const std::string& id) {
        auto& arr = data_["accounts"];
        json next = json::array();
        for (auto& a : arr) {
            if (a.value("_id", "") != id) next.push_back(std::move(a));
        }
        arr = std::move(next);
        save();
    }

    json find_account(const std::string& id) const {
        for (const auto& a : data_["accounts"]) {
            if (a.value("_id", "") == id) return a;
        }
        return json();
    }

    void add_category(const std::string& name) {
        if (name.empty()) return;
        data_["categories"].push_back(json{
            {"_id", gen_uuid()},
            {"name", name},
            {"color", "#6366f1"}
        });
        save();
    }

    void delete_category(const std::string& id) {
        auto& arr = data_["categories"];
        json next = json::array();
        for (auto& c : arr) {
            if (c.value("_id", "") != id) next.push_back(std::move(c));
        }
        arr = std::move(next);
        save();
    }

    void add_platform(const std::string& name, const std::string& color) {
        if (name.empty()) return;
        std::string slug = name;
        for (char& ch : slug) {
            ch = (ch == ' ') ? '-' : (char)std::tolower((unsigned char)ch);
        }
        data_["platforms"].push_back(json{
            {"_id", gen_uuid()},
            {"slug", slug},
            {"name", name},
            {"color", color.empty() ? "#6366f1" : color},
            {"isDefault", false},
            {"order", (int)data_["platforms"].size()}
        });
        save();
    }

    void delete_platform(const std::string& id) {
        auto& arr = data_["platforms"];
        json next = json::array();
        for (auto& p : arr) {
            if (p.value("_id", "") != id) next.push_back(std::move(p));
        }
        arr = std::move(next);
        save();
    }

    fs::path dir() const { return dir_; }

private:
    void seed_defaults() {
        if (data_["platforms"].empty()) {
            data_["platforms"] = json::array({
                {{"_id","platform-riot"},{"slug","riot"},{"name","Riot Games"},{"color","#ef4444"},{"isDefault",true},{"order",0}},
                {{"_id","platform-steam"},{"slug","steam"},{"name","Steam"},{"color","#38bdf8"},{"isDefault",true},{"order",1}},
                {{"_id","platform-albion"},{"slug","albion"},{"name","Albion Online"},{"color","#a855f7"},{"isDefault",false},{"order",2}}
            });
            save();
        }
    }

    fs::path dir_;
    fs::path path_;
    json data_;
};

} // namespace gv
