#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "include_rules.h"

using arch::AllowEntry;
using arch::checkSource;
using arch::compare;
using arch::parseAllowlist;
using arch::Violation;

namespace {

bool hasViolation(const std::vector<Violation>& found, const std::string& target, const std::string& rule) {
    for (const auto& v : found) {
        if (v.target == target && v.rule == rule) {
            return true;
        }
    }
    return false;
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace

// ---- AR1：core 只能依賴標準函式庫與 core 自己 ----

TEST(ArchitectureTest, AR1_CoreMayNotIncludeQt) {
    const auto found = checkSource("src/core/board.h", "#include <QObject>\n#include <QtCore/QString>\n");
    EXPECT_TRUE(hasViolation(found, "QObject", "AR1"));
    EXPECT_TRUE(hasViolation(found, "QtCore/QString", "AR1"));
}

TEST(ArchitectureTest, AR1_CoreMayNotIncludeOuterLayers) {
    const auto found = checkSource("src/core/ai_engine.cpp",
                                   "#include \"app/game_controller.h\"\n"
                                   "#include \"net/protocol.h\"\n"
                                   "#  include \"ui/hud_model.h\"\n");
    EXPECT_TRUE(hasViolation(found, "app/game_controller.h", "AR1"));
    EXPECT_TRUE(hasViolation(found, "net/protocol.h", "AR1"));
    EXPECT_TRUE(hasViolation(found, "ui/hud_model.h", "AR1"));
}

TEST(ArchitectureTest, AR1_CoreMayIncludeStandardLibraryAndCore) {
    const auto found = checkSource("src/core/board.cpp",
                                   "#include <vector>\n#include <random>\n#include <queue>\n"
                                   "#include \"core/board.h\"\n#include \"core/types.h\"\n");
    EXPECT_TRUE(found.empty());
}

TEST(ArchitectureTest, AR1_ReportsFileOfViolation) {
    const auto found = checkSource("src/core/board.h", "#include <QObject>\n");
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0], (Violation{"src/core/board.h", "QObject", "AR1"}));
}

// ---- AR2：core 不讀系統時間、不用亂數裝置 ----

TEST(ArchitectureTest, AR2_CoreMayNotUseRandomDeviceOrSystemClock) {
    const auto found = checkSource("src/core/ai_engine.cpp",
                                   "std::random_device rd;\n"
                                   "auto t = std::chrono::system_clock::now();\n"
                                   "auto u = std::chrono::steady_clock::now();\n"
                                   "auto w = std::chrono::high_resolution_clock::now();\n");
    EXPECT_TRUE(hasViolation(found, "random_device", "AR2"));
    EXPECT_TRUE(hasViolation(found, "system_clock", "AR2"));
    EXPECT_TRUE(hasViolation(found, "steady_clock", "AR2"));
    EXPECT_TRUE(hasViolation(found, "high_resolution_clock", "AR2"));
}

TEST(ArchitectureTest, AR2_IgnoresCommentsAndStrings) {
    const auto found = checkSource("src/core/ai_engine.cpp",
                                   "// 不用 std::random_device\n"
                                   "/* system_clock\n   steady_clock */\n"
                                   "const char* s = \"random_device\";\n"
                                   "std::mt19937 rng(seed);  // 不用 random_device\n");
    EXPECT_TRUE(found.empty());
}

TEST(ArchitectureTest, AR2_OnlyWholeWords) {
    const auto found = checkSource("src/core/ai_engine.cpp", "int my_random_device_count = 0;\n");
    EXPECT_TRUE(found.empty());
}

TEST(ArchitectureTest, AR2_OnlyAppliesToCore) {
    const auto found = checkSource("src/app/game_clock.cpp", "auto t = std::chrono::steady_clock::now();\n");
    EXPECT_FALSE(hasViolation(found, "steady_clock", "AR2"));
}

// ---- AR3：net 不依賴 app、ui ----

TEST(ArchitectureTest, AR3_NetMayNotIncludeAppOrUi) {
    const auto found = checkSource("src/net/protocol.cpp",
                                   "#include \"app/game_controller.h\"\n#include \"ui/main_window.h\"\n");
    EXPECT_TRUE(hasViolation(found, "app/game_controller.h", "AR3"));
    EXPECT_TRUE(hasViolation(found, "ui/main_window.h", "AR3"));
}

TEST(ArchitectureTest, AR3_NetMayIncludeQtAndCore) {
    const auto found = checkSource("src/net/network_manager.h",
                                   "#include <QTcpSocket>\n#include \"core/types.h\"\n#include \"net/protocol.h\"\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR4：app 不依賴 ui ----

TEST(ArchitectureTest, AR4_AppMayNotIncludeUi) {
    const auto found = checkSource("src/app/local_session.cpp", "#include \"ui/hud_model.h\"\n");
    EXPECT_TRUE(hasViolation(found, "ui/hud_model.h", "AR4"));
}

// ---- AR5：app 不直接依賴 Qt 與具體的網路實作（Clean Architecture 目標） ----

TEST(ArchitectureTest, AR5_AppMayNotIncludeQtOrNet) {
    const auto found = checkSource("src/app/host_session.h",
                                   "#include <QTimer>\n#include \"net/network_manager.h\"\n");
    EXPECT_TRUE(hasViolation(found, "QTimer", "AR5"));
    EXPECT_TRUE(hasViolation(found, "net/network_manager.h", "AR5"));
}

TEST(ArchitectureTest, AR5_AppMayIncludeCoreAndApp) {
    const auto found = checkSource("src/app/game_controller.cpp",
                                   "#include <algorithm>\n#include \"core/rule_checker.h\"\n"
                                   "#include \"app/game_controller.h\"\n");
    EXPECT_TRUE(found.empty());
}

TEST(ArchitectureTest, AR5_UiMayIncludeQtAppInterfacesAndCompose) {
    const auto found = checkSource("src/ui/main_window.cpp",
                                   "#include <QWidget>\n#include \"app/game_session.h\"\n"
                                   "#include \"compose/session_factory.h\"\n#include \"core/config.h\"\n");
    EXPECT_TRUE(found.empty());
}

TEST(ArchitectureTest, AR5_IgnoresCommentedOutInclude) {
    const auto found = checkSource("src/app/game_controller.h", "// #include <QObject>\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR7：platform 只放 core 介面的 Qt 實作，不依賴 app、net、ui ----

TEST(ArchitectureTest, AR7_PlatformMayNotIncludeAppNetOrUi) {
    const auto found = checkSource("src/platform/qt_clock.h",
                                   "#include \"app/game_clock.h\"\n#include \"net/protocol.h\"\n"
                                   "#include \"ui/hud_model.h\"\n");
    EXPECT_TRUE(hasViolation(found, "app/game_clock.h", "AR7"));
    EXPECT_TRUE(hasViolation(found, "net/protocol.h", "AR7"));
    EXPECT_TRUE(hasViolation(found, "ui/hud_model.h", "AR7"));
}

TEST(ArchitectureTest, AR7_PlatformMayIncludeQtAndCore) {
    const auto found = checkSource("src/platform/qt_clock.cpp",
                                   "#include <QTimer>\n#include \"core/clock.h\"\n#include \"platform/qt_clock.h\"\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR8：compose 是組裝層，不依賴 ui ----

TEST(ArchitectureTest, AR8_ComposeMayNotIncludeUi) {
    const auto found = checkSource("src/compose/session_factory.cpp", "#include \"ui/main_window.h\"\n");
    EXPECT_TRUE(hasViolation(found, "ui/main_window.h", "AR8"));
}

TEST(ArchitectureTest, AR8_ComposeMayIncludeAppNetPlatformAndQt) {
    const auto found = checkSource("src/compose/session_factory.cpp",
                                   "#include <QHostAddress>\n#include \"app/host_session.h\"\n"
                                   "#include \"net/network_manager.h\"\n#include \"platform/qt_clock.h\"\n"
                                   "#include \"core/clock.h\"\n#include \"compose/session_factory.h\"\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR9：ui 不自己組裝 Session，交給 compose ----

TEST(ArchitectureTest, AR9_UiMayNotIncludeNetPlatformOrConcreteSessions) {
    const auto found = checkSource("src/ui/main_window.cpp",
                                   "#include \"net/network_manager.h\"\n#include \"platform/qt_clock.h\"\n"
                                   "#include \"app/local_session.h\"\n#include \"app/host_session.h\"\n"
                                   "#include \"app/remote_session.h\"\n");
    EXPECT_TRUE(hasViolation(found, "net/network_manager.h", "AR9"));
    EXPECT_TRUE(hasViolation(found, "platform/qt_clock.h", "AR9"));
    EXPECT_TRUE(hasViolation(found, "app/local_session.h", "AR9"));
    EXPECT_TRUE(hasViolation(found, "app/host_session.h", "AR9"));
    EXPECT_TRUE(hasViolation(found, "app/remote_session.h", "AR9"));
}

TEST(ArchitectureTest, AR9_MainCppIsCompositionRoot) {
    const auto found = checkSource("src/main.cpp",
                                   "#include \"platform/qt_clock.h\"\n#include \"compose/session_factory.h\"\n"
                                   "#include \"ui/main_window.h\"\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR10：PlayerView 不帶 PlayerState（E5，R6） ----

TEST(ArchitectureTest, AR10_PlayerViewMayNotIncludePlayerState) {
    const auto found = checkSource("src/core/player_view.h",
                                   "#include \"core/board.h\"\n#include \"core/player_state.h\"\n");
    EXPECT_TRUE(hasViolation(found, "core/player_state.h", "AR10"));
    EXPECT_FALSE(hasViolation(found, "core/board.h", "AR10"));
}

TEST(ArchitectureTest, AR10_OtherCoreFilesMayIncludePlayerState) {
    const auto found = checkSource("src/core/energy_manager.h", "#include \"core/player_state.h\"\n");
    EXPECT_TRUE(found.empty());
}

// ---- AR6：違規和白名單完全一致 ----

TEST(ArchitectureTest, AR6_ParsesAllowlist) {
    const auto entries = parseAllowlist(
        "# 已知違規\n"
        "\n"
        "src/app/host_session.h   net/network_manager.h   R2\n"
        "src/app/game_session.h   QObject   接受   # UI 用 signal\n");
    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0].file, "src/app/host_session.h");
    EXPECT_EQ(entries[0].target, "net/network_manager.h");
    EXPECT_EQ(entries[0].plan, "R2");
    EXPECT_EQ(entries[1].target, "QObject");
    EXPECT_EQ(entries[1].plan, "接受");
}

TEST(ArchitectureTest, AR6_AllowlistedViolationPasses) {
    const std::vector<Violation> found{{"src/app/host_session.h", "QTimer", "AR5"}};
    const auto result = compare(found, {{"src/app/host_session.h", "QTimer", "R3"}});
    EXPECT_TRUE(result.unexpected.empty());
    EXPECT_TRUE(result.stale.empty());
}

TEST(ArchitectureTest, AR6_NewViolationFails) {
    const std::vector<Violation> found{{"src/app/host_session.h", "QTimer", "AR5"},
                                       {"src/app/game_controller.cpp", "QTimer", "AR5"}};
    const auto result = compare(found, {{"src/app/host_session.h", "QTimer", "R3"}});
    ASSERT_EQ(result.unexpected.size(), 1u);
    EXPECT_EQ(result.unexpected[0].file, "src/app/game_controller.cpp");
}

TEST(ArchitectureTest, AR6_FixedViolationMustBeRemovedFromAllowlist) {
    const auto result = compare({}, {{"src/app/host_session.h", "QTimer", "R3"}});
    ASSERT_EQ(result.stale.size(), 1u);
    EXPECT_EQ(result.stale[0].target, "QTimer");
}

TEST(ArchitectureTest, AR6_AllowlistMatchesSameHeaderInOtherFileOnlyByFile) {
    const std::vector<Violation> found{{"src/app/remote_session.h", "QTimer", "AR5"}};
    const auto result = compare(found, {{"src/app/host_session.h", "QTimer", "R3"}});
    EXPECT_EQ(result.unexpected.size(), 1u);
    EXPECT_EQ(result.stale.size(), 1u);
}

// ---- 真實的原始碼 ----

TEST(ArchitectureTest, AR6_SourceTreeMatchesAllowlist) {
    const std::filesystem::path root = GOMOKU_SOURCE_DIR;
    const std::filesystem::path allowlistPath = root / "tests/arch/architecture_allowlist.txt";
    ASSERT_TRUE(std::filesystem::exists(allowlistPath)) << allowlistPath;

    const auto found = arch::scanTree(root);
    const auto result = compare(found, parseAllowlist(readFile(allowlistPath)));

    for (const auto& v : result.unexpected) {
        ADD_FAILURE() << v.rule << " 新的架構違規：" << v.file << " 使用了 " << v.target
                      << "（design §2.2；修掉它，不要加進白名單）";
    }
    for (const auto& e : result.stale) {
        ADD_FAILURE() << "AR6 已經修好，請從 tests/arch/architecture_allowlist.txt 刪掉這一行：" << e.file << " "
                      << e.target;
    }
}

TEST(ArchitectureTest, AR6_ScanFindsKnownViolations) {
    // 確認掃描真的有讀到檔案，避免路徑錯了而什麼都沒掃到就通過
    const auto found = arch::scanTree(GOMOKU_SOURCE_DIR);
    EXPECT_TRUE(hasViolation(found, "QObject", "AR5"));
}
