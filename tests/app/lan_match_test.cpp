#include "lan_fixture.h"

// T22：心跳、斷線、離開與再來一局（localhost 整合測試）

class LanMatchTest : public LanFixture {
protected:
    void finishByJoinerLine() {
        for (int x = 0; x < 5; ++x) {
            joiner->request(PlaceAction{PlayerId::White, {x, 3}});
        }
        ASSERT_TRUE(waitUntil([&] { return hostStatus() == GameStatus::WhiteWon && joinerStatus() == GameStatus::WhiteWon; }));
    }
};

TEST_F(LanMatchTest, N8_JoinerLeavesDuringMatch) {
    startMatch();
    joiner->leave();
    ASSERT_TRUE(waitUntil([&] { return hostLog.opponentLeft == 1; }));
    EXPECT_EQ(hostStatus(), GameStatus::Aborted);  // W5：不計勝負
    processEventsFor(2 * fastLanConfig().timeout);
    EXPECT_EQ(hostLog.connectionLost, 0);  // 是「對手已離開」，不是「連線中斷」
    EXPECT_EQ(joinLog.connectionLost, 0);
}

TEST_F(LanMatchTest, N8_HostLeavesDuringMatch) {
    startMatch();
    host->leave();
    ASSERT_TRUE(waitUntil([&] { return joinLog.opponentLeft == 1; }));
    EXPECT_EQ(joinerStatus(), GameStatus::Aborted);
    processEventsFor(2 * fastLanConfig().timeout);
    EXPECT_EQ(joinLog.connectionLost, 0);
}

TEST_F(LanMatchTest, G4b_LeaveDuringSkillSelect) {
    joiner->selectSkill(PlayerId::White, SkillId::Destroy);
    host->leave();
    ASSERT_TRUE(waitUntil([&] { return joinLog.opponentLeft == 1; }));
    EXPECT_EQ(joinerStatus(), GameStatus::Aborted);
}

TEST_F(LanMatchTest, G4_LeaveAfterGameOverKeepsResult) {
    startMatch();
    finishByJoinerLine();
    joiner->leave();
    ASSERT_TRUE(waitUntil([&] { return hostLog.opponentLeft == 1; }));
    EXPECT_EQ(hostStatus(), GameStatus::WhiteWon);  // 已經結束的對局不改成中止
}

TEST_F(LanMatchTest, N9_RematchAccepted) {
    startMatch();
    host->request(PlaceAction{PlayerId::Black, {7, 7}});
    joiner->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return hostLog.rematchRequested == 1; }));
    EXPECT_EQ(hostStatus(), GameStatus::Running);  // 等待回覆期間對局照常進行
    host->answerRematch(true);
    ASSERT_TRUE(waitUntil([&] { return hostStatus() == GameStatus::SkillSelect && joinerStatus() == GameStatus::SkillSelect; }));
    EXPECT_TRUE(joiner->viewFor(PlayerId::White).board.isEmpty({7, 7}));
    EXPECT_EQ(joinLog.rematchDeclined, 0);
}

TEST_F(LanMatchTest, N9_RematchAcceptedByJoiner) {
    startMatch();
    host->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return joinLog.rematchRequested == 1; }));
    joiner->answerRematch(true);
    ASSERT_TRUE(waitUntil([&] { return hostStatus() == GameStatus::SkillSelect && joinerStatus() == GameStatus::SkillSelect; }));
}

TEST_F(LanMatchTest, N9_RematchDeclinedMatchContinues) {
    startMatch();
    host->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return joinLog.rematchRequested == 1; }));
    joiner->answerRematch(false);
    ASSERT_TRUE(waitUntil([&] { return hostLog.rematchDeclined == 1; }));
    EXPECT_EQ(hostStatus(), GameStatus::Running);
    EXPECT_EQ(joinerStatus(), GameStatus::Running);
    // 拒絕後可以再邀請
    host->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return joinLog.rematchRequested == 2; }));
}

TEST_F(LanMatchTest, N9_OnlyOnePendingInvite) {
    startMatch();
    host->requestRematch();
    host->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return joinLog.rematchRequested == 1; }));
    processEventsFor(100);
    EXPECT_EQ(joinLog.rematchRequested, 1);
}

TEST_F(LanMatchTest, N9_CrossingInvitesRestart) {
    startMatch();
    host->requestRematch();
    joiner->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return hostStatus() == GameStatus::SkillSelect && joinerStatus() == GameStatus::SkillSelect; }));
    EXPECT_EQ(hostLog.rematchDeclined + joinLog.rematchDeclined, 0);
}

TEST_F(LanMatchTest, G4_RematchAfterGameNeedsBoth) {
    startMatch();
    finishByJoinerLine();
    host->requestRematch();
    processEventsFor(200);
    EXPECT_EQ(hostStatus(), GameStatus::WhiteWon);  // 只有一方按，還不重開
    EXPECT_EQ(joinLog.rematchRequested, 0);         // 結束後不是 N9 的邀請
    joiner->requestRematch();
    ASSERT_TRUE(waitUntil([&] { return hostStatus() == GameStatus::SkillSelect && joinerStatus() == GameStatus::SkillSelect; }));
    // 新的一局照常進行
    startMatch();
    joiner->request(PlaceAction{PlayerId::White, {1, 1}});
    ASSERT_TRUE(waitUntil([&] { return host->viewFor(PlayerId::Black).board.at({1, 1}) == Cell::White; }));
}

TEST_F(LanMatchTest, N9_RematchRequestIgnoredDuringSkillSelect) {
    joiner->requestRematch();
    processEventsFor(100);
    EXPECT_EQ(hostLog.rematchRequested, 0);
}

// ---- 加入方與主機一起跑的端對端測試（原本在 remote_session_test.cpp） ----

TEST_F(LanMatchTest, N7_JoinerUsesHostSettings) {
    const PlayerView view = joiner->viewFor(PlayerId::White);
    EXPECT_EQ(view.me, PlayerId::White);
    EXPECT_EQ(view.mode, MatchMode::ScoreTarget);
    EXPECT_EQ(view.targetScore, 5);
}

TEST_F(LanMatchTest, U7_OpponentReadyBothWays) {
    joiner->selectSkill(PlayerId::White, SkillId::Destroy);
    joiner->confirmSkill(PlayerId::White);
    ASSERT_TRUE(waitUntil([&] { return hostLog.opponentReady == 1; }));
    EXPECT_EQ(joinLog.opponentReady, 0);
    host->selectSkill(PlayerId::Black, SkillId::Dominate);
    host->confirmSkill(PlayerId::Black);
    ASSERT_TRUE(waitUntil([&] { return joinLog.opponentReady == 1; }));
    ASSERT_TRUE(waitUntil([&] { return joinerStatus() == GameStatus::Running; }));
    EXPECT_EQ(joiner->viewFor(PlayerId::White).self.skill, SkillId::Destroy);
}

TEST_F(LanMatchTest, N3_RequestWaitsForHost) {
    startMatch();
    joiner->request(PlaceAction{PlayerId::White, {4, 4}});
    EXPECT_TRUE(joiner->viewFor(PlayerId::White).board.isEmpty({4, 4}));  // 還沒收到主機的結果
    ASSERT_TRUE(waitUntil([&] { return joiner->viewFor(PlayerId::White).board.at({4, 4}) == Cell::White; }));
    EXPECT_EQ(host->viewFor(PlayerId::Black).board.at({4, 4}), Cell::White);
    EXPECT_EQ(joiner->viewFor(PlayerId::White).self.energy, config.startEnergy - 1);
}

TEST_F(LanMatchTest, P6_RejectReportsReasonAndCell) {
    startMatch();
    host->request(PlaceAction{PlayerId::Black, {6, 6}});
    ASSERT_TRUE(waitUntil([&] { return joiner->viewFor(PlayerId::White).board.at({6, 6}) == Cell::Black; }));
    joiner->request(PlaceAction{PlayerId::White, {6, 6}});
    ASSERT_TRUE(waitUntil([&] { return joinLog.rejections.size() == 1; }));
    EXPECT_EQ(joinLog.rejections[0].first, RejectReason::Occupied);
    ASSERT_TRUE(joinLog.rejections[0].second.has_value());
    EXPECT_EQ(joinLog.rejections[0].second->x, 6);
    EXPECT_EQ(joinLog.rejections[0].second->y, 6);
}

TEST_F(LanMatchTest, E5_JoinerSeesOnlyOwnEnergy) {
    startMatch();
    host->request(PlaceAction{PlayerId::Black, {0, 0}});
    host->request(PlaceAction{PlayerId::Black, {2, 0}});
    ASSERT_TRUE(waitUntil([&] { return joiner->viewFor(PlayerId::White).board.at({2, 0}) == Cell::Black; }));
    EXPECT_EQ(joiner->viewFor(PlayerId::White).self.energy, config.startEnergy);
    EXPECT_EQ(host->viewFor(PlayerId::Black).self.energy, config.startEnergy - 2);
}

TEST_F(LanMatchTest, S1_OpponentSkillRevealedAfterUse) {
    startMatch();
    EXPECT_FALSE(joiner->viewFor(PlayerId::White).opponentSkillRevealed.has_value());
    host->request(SkillAction{PlayerId::Black, SkillId::Dominate, std::nullopt});
    ASSERT_TRUE(waitUntil([&] { return joiner->viewFor(PlayerId::White).opponentSkillRevealed.has_value(); }));
    EXPECT_EQ(*joiner->viewFor(PlayerId::White).opponentSkillRevealed, SkillId::Dominate);
}

TEST_F(LanMatchTest, SX2_JoinerDestroyIsVisibleToBoth) {
    startMatch();
    joiner->request(SkillAction{PlayerId::White, SkillId::Destroy, Pos{7, 7}});
    ASSERT_TRUE(waitUntil([&] { return joiner->viewFor(PlayerId::White).board.at({7, 7}) == Cell::Destroyed; }));
    EXPECT_EQ(host->viewFor(PlayerId::Black).board.at({5, 5}), Cell::Destroyed);
    EXPECT_EQ(*host->viewFor(PlayerId::Black).opponentSkillRevealed, SkillId::Destroy);
}

TEST_F(LanMatchTest, U11_W8_LinesClearedAndGameOverReachJoiner) {
    startMatch();
    for (int x = 0; x < 5; ++x) {
        joiner->request(PlaceAction{PlayerId::White, {x, 3}});
    }
    ASSERT_TRUE(waitUntil([&] { return joinLog.cleared.size() == 1 && !joinLog.gameOver.empty(); }));
    EXPECT_EQ(joinLog.cleared[0][0].stones.size(), 5u);
    EXPECT_EQ(joinLog.gameOver, std::vector<GameStatus>{GameStatus::WhiteWon});
    EXPECT_EQ(joinerStatus(), GameStatus::WhiteWon);
    EXPECT_EQ(joiner->viewFor(PlayerId::White).scores[1], 5);
    EXPECT_EQ(hostStatus(), GameStatus::WhiteWon);
}
