#pragma once

#include <windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include "json.hpp"
#include "store.hpp"

namespace gv {

inline std::wstring to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

inline std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::string url_encode(const std::string& val) {
    std::ostringstream esc;
    esc.fill('0');
    esc << std::hex << std::uppercase;
    for (unsigned char c : val) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            esc << c;
        } else {
            esc << '%' << std::setw(2) << (int)c;
        }
    }
    return esc.str();
}

struct HttpResponse {
    int status = 0;
    std::string body;
    std::string error;
};

inline HttpResponse https_get(const std::string& host, const std::string& path, const std::string& riot_token = "") {
    HttpResponse res;
    HINTERNET hSession = WinHttpOpen(L"GameVault-CPP/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { res.error = "WinHttpOpen başarısız"; return res; }
    WinHttpSetTimeouts(hSession, 8000, 8000, 8000, 12000);

    HINTERNET hConnect = WinHttpConnect(hSession, to_wide(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); res.error = "Sunucuya bağlanılamadı"; return res; }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", to_wide(path).c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.error = "İstek oluşturulamadı";
        return res;
    }

    std::wstring headers = L"Accept: application/json\r\n";
    if (!riot_token.empty()) {
        headers += L"X-Riot-Token: " + to_wide(riot_token) + L"\r\n";
    }

    BOOL ok = WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)headers.size(),
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);

    if (!ok) {
        res.error = "Ağ isteği başarısız oldu.";
    } else {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        res.status = (int)status;

        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (WinHttpReadData(hRequest, chunk.data(), avail, &read) && read > 0) {
                chunk.resize(read);
                res.body += chunk;
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return res;
}

inline std::string routing_region(const std::string& platform) {
    std::string p = platform;
    for (auto& c : p) c = (char)std::toupper((unsigned char)c);
    if (p == "NA1" || p == "BR1" || p == "LA1" || p == "LA2") return "americas";
    if (p == "KR" || p == "JP1") return "asia";
    if (p == "OC1") return "sea";
    return "europe";
}

inline std::string to_lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline std::string format_rank(const std::string& tier, const std::string& rank, int lp) {
    if (tier == "MASTER" || tier == "GRANDMASTER" || tier == "CHALLENGER") {
        return tier + " " + std::to_string(lp) + " LP";
    }
    return tier + " " + rank + " " + std::to_string(lp) + " LP";
}

inline std::pair<bool, std::string> verify_riot_key(const std::string& key) {
    if (key.rfind("RGAPI-", 0) != 0) {
        return {false, "API anahtarı 'RGAPI-' ile başlamalıdır."};
    }
    auto r = https_get("tr1.api.riotgames.com", "/lol/status/v4/platform-data", key);
    if (!r.error.empty()) return {false, r.error};
    if (r.status == 200) return {true, "OK"};
    if (r.status == 401 || r.status == 403) {
        return {false, "API Anahtarı geçersiz veya 24 saatlik süresi dolmuş (HTTP " + std::to_string(r.status) + ")."};
    }
    return {false, "Riot API HTTP " + std::to_string(r.status)};
}

inline std::pair<bool, std::string> sync_riot_account(json& acc, const std::string& api_key, bool fetch_matches) {
    if (api_key.empty()) {
        return {false, "Riot API Anahtarı kayıtlı değil. Ayarlar bölümünden ekleyin."};
    }
    std::string platform = acc.value("platform", "TR1");
    if (platform.empty()) platform = "TR1";
    std::string plat_lower = to_lower(platform);
    std::string region = routing_region(platform);
    std::string puuid = acc.value("puuid", "");

    // 1. PUUID
    if (puuid.empty()) {
        std::string riot_id = acc.value("riotId", "");
        auto hash_pos = riot_id.find('#');
        if (hash_pos == std::string::npos) {
            return {false, "Riot ID 'İsim#ETİKET' formatında olmalıdır."};
        }
        std::string gname = riot_id.substr(0, hash_pos);
        std::string tag = riot_id.substr(hash_pos + 1);
        auto r = https_get(region + ".api.riotgames.com",
                           "/riot/account/v1/accounts/by-riot-id/" + url_encode(gname) + "/" + url_encode(tag),
                           api_key);
        if (!r.error.empty()) return {false, r.error};
        if (r.status == 401) return {false, "Riot API Anahtarı geçersiz veya süresi dolmuş (401)."};
        if (r.status == 404) return {false, "Hesap Riot sunucularında bulunamadı (404)."};
        if (r.status != 200) return {false, "Riot Account API HTTP " + std::to_string(r.status)};
        auto j = json::parse(r.body, nullptr, false);
        puuid = j.value("puuid", "");
        if (puuid.empty()) return {false, "PUUID alınamadı."};
        acc["puuid"] = puuid;
        if (j.contains("gameName") && j.contains("tagLine")) {
            acc["riotId"] = j["gameName"].get<std::string>() + "#" + j["tagLine"].get<std::string>();
        }
    }

    // 2. Summoner v4
    {
        auto r = https_get(plat_lower + ".api.riotgames.com",
                           "/lol/summoner/v4/summoners/by-puuid/" + url_encode(puuid),
                           api_key);
        if (r.status == 200) {
            auto j = json::parse(r.body, nullptr, false);
            if (j.contains("summonerLevel")) acc["level"] = j["summonerLevel"];
            if (j.contains("profileIconId")) acc["profileIconId"] = j["profileIconId"];
        }
    }

    // 3. League v4
    {
        auto r = https_get(plat_lower + ".api.riotgames.com",
                           "/lol/league/v4/entries/by-puuid/" + url_encode(puuid),
                           api_key);
        if (r.status == 200) {
            auto entries = json::parse(r.body, nullptr, false);
            json solo = nullptr, flex = nullptr;
            if (entries.is_array()) {
                for (const auto& e : entries) {
                    std::string qt = e.value("queueType", "");
                    std::string tier = e.value("tier", "");
                    std::string rk = e.value("rank", "");
                    int lp = e.value("leaguePoints", 0);
                    json det{
                        {"tier", tier}, {"rank", rk}, {"lp", lp},
                        {"wins", e.value("wins", 0)}, {"losses", e.value("losses", 0)},
                        {"formattedRank", format_rank(tier, rk, lp)}
                    };
                    if (qt == "RANKED_SOLO_5x5") solo = det;
                    else if (qt == "RANKED_FLEX_SR") flex = det;
                }
            }
            acc["ranks"] = json{{"solo", solo}, {"flex", flex}};
            acc["rank"] = solo.is_object() ? solo["formattedRank"].get<std::string>() : "UNRANKED";
        }
    }

    // 4. Match v5 (last 5)
    if (fetch_matches) {
        auto r = https_get(region + ".api.riotgames.com",
                           "/lol/match/v5/matches/by-puuid/" + url_encode(puuid) + "/ids?count=5",
                           api_key);
        if (r.status == 200) {
            auto ids = json::parse(r.body, nullptr, false);
            if (ids.is_array() && !ids.empty()) {
                acc["lastMatchId"] = ids[0].get<std::string>();
                json matches = json::array();
                for (const auto& mid_val : ids) {
                    std::string mid = mid_val.get<std::string>();
                    auto mr = https_get(region + ".api.riotgames.com", "/lol/match/v5/matches/" + mid, api_key);
                    if (mr.status == 200) {
                        auto mj = json::parse(mr.body, nullptr, false);
                        if (mj.contains("info") && mj["info"].contains("participants")) {
                            const auto& info = mj["info"];
                            for (const auto& p : info["participants"]) {
                                if (p.value("puuid", "") == puuid) {
                                    int cs = p.value("totalMinionsKilled", 0) + p.value("neutralMinionsKilled", 0);
                                    matches.push_back(json{
                                        {"matchId", mid},
                                        {"gameDuration", info.value("gameDuration", 0)},
                                        {"gameCreation", info.value("gameCreation", 0LL)},
                                        {"queueId", info.value("queueId", 0)},
                                        {"win", p.value("win", false)},
                                        {"championName", p.value("championName", "")},
                                        {"championId", p.value("championId", 0)},
                                        {"kills", p.value("kills", 0)},
                                        {"deaths", p.value("deaths", 0)},
                                        {"assists", p.value("assists", 0)},
                                        {"cs", cs},
                                        {"role", p.value("role", "")},
                                        {"lane", p.value("lane", "")}
                                    });
                                    break;
                                }
                            }
                        }
                    }
                }
                if (!matches.empty()) acc["matches"] = matches;
            }
        }
    }

    acc["lastCheckedAt"] = now_iso8601();
    return {true, "OK"};
}

inline std::pair<bool, std::string> sync_albion_account(json& acc) {
    std::string plat = to_lower(acc.value("platform", ""));
    std::string host = "gameinfo.albiononline.com";
    if (plat.find("eu") != std::string::npos || plat.find("ams") != std::string::npos) host = "gameinfo-ams.albiononline.com";
    else if (plat.find("asia") != std::string::npos || plat.find("sg") != std::string::npos) host = "gameinfo-sgp.albiononline.com";

    std::string name = acc.value("riotId", "");
    auto r = https_get(host, "/api/gameinfo/search?q=" + url_encode(name));
    if (!r.error.empty()) return {false, r.error};
    if (r.status != 200) return {false, "Albion API HTTP " + std::to_string(r.status)};
    auto j = json::parse(r.body, nullptr, false);
    if (!j.contains("players") || !j["players"].is_array() || j["players"].empty()) {
        return {false, "Albion karakteri bulunamadı."};
    }
    const auto& p = j["players"][0];
    long long fame = p.value("KillFame", 0LL);
    std::string guild = p.contains("GuildName") && p["GuildName"].is_string() ? p["GuildName"].get<std::string>() : "";
    std::string tier = fame >= 100000000 ? "Tier 8 (Elder)" :
                       fame >= 40000000  ? "Tier 7 (Grandmaster)" :
                       fame >= 15000000  ? "Tier 6 (Master)" :
                       fame >= 3000000   ? "Tier 5 (Expert)" : "Tier 4 (Adept)";
    acc["rank"] = guild.empty() ? tier : ("[" + guild + "] " + tier);
    acc["level"] = (int)std::max(1LL, std::min(100LL, fame / 500000));
    acc["lastCheckedAt"] = now_iso8601();
    return {true, "OK"};
}

} // namespace gv
