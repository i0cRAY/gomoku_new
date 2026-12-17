#pragma once

#include <filesystem>
#include <string>
#include <vector>

// 架構守門測試的規則（design §2.2 AR1–AR10）。只給測試用，不屬於遊戲本體
namespace arch {

struct Violation {
    std::string file;    // 相對於專案根目錄，例如 "src/app/game_controller.h"
    std::string target;  // 被 include 的標頭（"QObject"、"net/network_manager.h"）或禁用的名稱（"random_device"）
    std::string rule;    // "AR1"–"AR5"、"AR7"–"AR10"

    bool operator==(const Violation&) const;
};

struct AllowEntry {
    std::string file;
    std::string target;
    std::string plan;  // 預計由哪一項修掉（"R2"–"R5"），或 "接受"
};

struct GuardResult {
    std::vector<Violation> unexpected;  // 白名單以外的違規
    std::vector<AllowEntry> stale;      // 白名單裡已經不存在的違規
};

// AR1–AR5、AR7–AR10：檢查一個檔案。path 決定它屬於哪一層，不在 src/core、net、app、platform、compose、ui 的檔案沒有限制
std::vector<Violation> checkSource(const std::string& path, const std::string& content);

// 白名單格式：每行「檔案 標頭 預計」，以空白分隔；# 之後是註解
std::vector<AllowEntry> parseAllowlist(const std::string& text);

// AR6
GuardResult compare(const std::vector<Violation>& found, const std::vector<AllowEntry>& allowlist);

// 掃描 root/src 底下所有 .h、.cpp
std::vector<Violation> scanTree(const std::filesystem::path& root);

}  // namespace arch
