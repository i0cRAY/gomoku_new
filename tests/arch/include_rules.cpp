#include "include_rules.h"

#include <algorithm>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

namespace arch {

namespace {

enum class Layer { Core, Net, App, Platform, Compose, Ui, Unrestricted };

constexpr const char* kForbiddenCoreNames[] = {"random_device", "system_clock", "steady_clock",
                                               "high_resolution_clock"};  // AR2

Layer layerOf(const std::string& path) {
    auto startsWith = [&](const char* prefix) { return path.rfind(prefix, 0) == 0; };
    if (startsWith("src/core/")) return Layer::Core;
    if (startsWith("src/net/")) return Layer::Net;
    if (startsWith("src/app/")) return Layer::App;
    if (startsWith("src/platform/")) return Layer::Platform;
    if (startsWith("src/compose/")) return Layer::Compose;
    if (startsWith("src/ui/")) return Layer::Ui;
    return Layer::Unrestricted;
}

// 把註解換成空白；keepStrings 為 false 時連字串、字元常值的內容也換掉。換行保留
std::string blankOut(const std::string& src, bool keepStrings) {
    std::string out = src;
    enum class State { Code, LineComment, BlockComment, String, Char } state = State::Code;
    for (std::size_t i = 0; i < src.size(); ++i) {
        const char c = src[i];
        const char next = i + 1 < src.size() ? src[i + 1] : '\0';
        auto blank = [&](std::size_t k) {
            if (out[k] != '\n') out[k] = ' ';
        };
        switch (state) {
            case State::Code:
                if (c == '/' && next == '/') {
                    state = State::LineComment;
                    blank(i);
                } else if (c == '/' && next == '*') {
                    state = State::BlockComment;
                    blank(i);
                    blank(++i);
                } else if (c == '"') {
                    state = State::String;
                } else if (c == '\'') {
                    state = State::Char;
                }
                break;
            case State::LineComment:
                if (c == '\n') {
                    state = State::Code;
                } else {
                    blank(i);
                }
                break;
            case State::BlockComment:
                if (c == '*' && next == '/') {
                    state = State::Code;
                    blank(i);
                    blank(++i);
                } else {
                    blank(i);
                }
                break;
            case State::String:
            case State::Char: {
                const char quote = state == State::String ? '"' : '\'';
                if (c == '\\' && next != '\0') {
                    if (!keepStrings) {
                        blank(i);
                        blank(i + 1);
                    }
                    ++i;
                } else if (c == quote || c == '\n') {
                    state = State::Code;
                } else if (!keepStrings) {
                    blank(i);
                }
                break;
            }
        }
    }
    return out;
}

struct Include {
    std::string header;
    bool angled;
};

std::vector<Include> includesOf(const std::string& code) {
    static const std::regex kInclude(R"(^\s*#\s*include\s*([<"])([^>"]+)[>"])");
    std::vector<Include> result;
    std::istringstream lines(code);
    std::string line;
    while (std::getline(lines, line)) {
        std::smatch m;
        if (std::regex_search(line, m, kInclude)) {
            result.push_back(Include{m[2].str(), m[1].str() == "<"});
        }
    }
    return result;
}

bool isQt(const Include& inc) { return inc.angled && !inc.header.empty() && inc.header[0] == 'Q'; }

bool isUnder(const Include& inc, const char* dir) { return !inc.angled && inc.header.rfind(dir, 0) == 0; }

// AR9：只有組裝層可以建立的具體 Session
constexpr const char* kConcreteSessions[] = {"app/local_session.h", "app/host_session.h", "app/remote_session.h"};

bool isConcreteSession(const Include& inc) {
    return !inc.angled && std::find(std::begin(kConcreteSessions), std::end(kConcreteSessions), inc.header) !=
                              std::end(kConcreteSessions);
}

// 這個 include 違反哪一條規則；沒有違反時回傳空字串
std::string ruleFor(Layer layer, const Include& inc) {
    switch (layer) {
        case Layer::Core:
            if (isQt(inc) || isUnder(inc, "app/") || isUnder(inc, "net/") || isUnder(inc, "ui/")) return "AR1";
            break;
        case Layer::Net:
            if (isUnder(inc, "app/") || isUnder(inc, "ui/")) return "AR3";
            break;
        case Layer::App:
            if (isUnder(inc, "ui/")) return "AR4";
            if (isQt(inc) || isUnder(inc, "net/")) return "AR5";
            break;
        case Layer::Platform:
            if (isUnder(inc, "app/") || isUnder(inc, "net/") || isUnder(inc, "ui/")) return "AR7";
            break;
        case Layer::Compose:
            if (isUnder(inc, "ui/")) return "AR8";
            break;
        case Layer::Ui:
            if (isUnder(inc, "net/") || isUnder(inc, "platform/") || isConcreteSession(inc)) return "AR9";
            break;
        case Layer::Unrestricted:
            break;
    }
    return {};
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace

bool Violation::operator==(const Violation& other) const {
    return file == other.file && target == other.target && rule == other.rule;
}

std::vector<Violation> checkSource(const std::string& path, const std::string& content) {
    const Layer layer = layerOf(path);
    std::vector<Violation> found;
    auto add = [&](const std::string& target, const std::string& rule) {
        Violation v{path, target, rule};
        if (std::find(found.begin(), found.end(), v) == found.end()) {
            found.push_back(std::move(v));
        }
    };

    for (const Include& inc : includesOf(blankOut(content, true))) {
        if (const std::string rule = ruleFor(layer, inc); !rule.empty()) {
            add(inc.header, rule);
        }
        // AR10：自己的狀態只用 SelfView 穿過邊界（E5，R6）
        if (path == "src/core/player_view.h" && !inc.angled && inc.header == "core/player_state.h") {
            add(inc.header, "AR10");
        }
    }

    if (layer == Layer::Core) {
        const std::string code = blankOut(content, false);
        for (const char* name : kForbiddenCoreNames) {
            if (std::regex_search(code, std::regex(std::string("\\b") + name + "\\b"))) {
                add(name, "AR2");
            }
        }
    }
    return found;
}

std::vector<AllowEntry> parseAllowlist(const std::string& text) {
    std::vector<AllowEntry> entries;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        AllowEntry entry;
        if (words >> entry.file >> entry.target) {
            words >> entry.plan;
            entries.push_back(std::move(entry));
        }
    }
    return entries;
}

GuardResult compare(const std::vector<Violation>& found, const std::vector<AllowEntry>& allowlist) {
    auto matches = [](const Violation& v, const AllowEntry& e) { return v.file == e.file && v.target == e.target; };
    GuardResult result;
    for (const auto& v : found) {
        if (std::none_of(allowlist.begin(), allowlist.end(), [&](const AllowEntry& e) { return matches(v, e); })) {
            result.unexpected.push_back(v);
        }
    }
    for (const auto& e : allowlist) {
        if (std::none_of(found.begin(), found.end(), [&](const Violation& v) { return matches(v, e); })) {
            result.stale.push_back(e);
        }
    }
    return result;
}

std::vector<Violation> scanTree(const std::filesystem::path& root) {
    std::set<std::string> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "src")) {
        const auto ext = entry.path().extension();
        if (entry.is_regular_file() && (ext == ".h" || ext == ".cpp")) {
            files.insert(std::filesystem::relative(entry.path(), root).generic_string());
        }
    }
    std::vector<Violation> found;
    for (const auto& file : files) {
        auto violations = checkSource(file, readFile(root / file));
        found.insert(found.end(), violations.begin(), violations.end());
    }
    return found;
}

}  // namespace arch
