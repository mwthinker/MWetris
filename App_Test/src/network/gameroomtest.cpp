#include "testutil.h"

#include <network/gameroom.h>
#include <network/server.h>

#include <gtest/gtest.h>
#include <gmock/gmock.h>

#include <memory>
#include <set>

using namespace ::testing;

namespace network {

	namespace {

		void assertEqSlot(const tp_s2c::GameLooby& gameLooby, int index, tp_s2c::GameLooby_SlotType slotType, const std::string& name, bool ai, const ClientId& clientId) {
			if (index >= gameLooby.slots().size()) {
				FAIL() << "index out of range, index = " << index;
			}
			auto slot = gameLooby.slots(index);
			ASSERT_EQ(slot.slot_type(), slotType) << "Error for slot index = " << index;
			ASSERT_EQ(slot.name(), name) << "Error for slot index = " << index;
			ASSERT_EQ(slot.ai(), false) << "Error for slot index = " << index;
			ASSERT_EQ(slot.client_id(), clientId) << "Error for slot index = " << index;
		}

	}

	class MockServer : public network::Server {
	public:
		MOCK_METHOD(void, sendToClient, (const ClientId& clientId, const google::protobuf::MessageLite& message), (override));
		MOCK_METHOD(void, triggerConnectedClientEvent, (const ConnectedClient& connectedClient), (override));
		MOCK_METHOD(void, triggerPlayerSlotEvent, (const std::vector<Slot>& slots), (override));
	};

	class GameRoomTest : public ::testing::Test {
	protected:
		GameRoomTest() {
		}

		~GameRoomTest() override {}

		void SetUp() override {
			gameRoom_ = std::make_shared<GameRoom>();
		}

		void TearDown() override {
			wrapperFromClient.Clear();
		}

		tp_c2s::Wrapper wrapperFromClient;
		tp_s2c::Wrapper wrapperToClient;
		NiceMock<MockServer> mockServer_;
		std::shared_ptr<GameRoom> gameRoom_;
	};

	void assertUniquePlayerIds(const tp_s2c::GameLooby& playerSlot, int size) {
		std::set<PlayerId> playerIds;
		for (const auto& slot : playerSlot.slots()) {
			playerIds.insert(slot.player_id());
		}
		ASSERT_EQ(playerIds.size(), size);
	}

	TEST_F(GameRoomTest, receiveJoinGameRoom) {
		// Given
		auto joinGameRoom = wrapperFromClient.mutable_join_game_room();
		fromCppToProto(GameRoomId{"game room id"}, *joinGameRoom->mutable_game_room_id());

		// When
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		// Then
		ASSERT_EQ(gameRoom_->getConnectedClientIds().size(), 1);
		ASSERT_EQ(gameRoom_->getConnectedClientIds()[0].clientId, ClientId{"client uuid 0"});
	}

	TEST_F(GameRoomTest, receiveGameRoomCreated) {
		// Given
		auto createGameRoom = wrapperFromClient.mutable_create_game_room();
		createGameRoom->set_name("name");

		// When
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		// Then
		ASSERT_EQ(gameRoom_->getConnectedClientIds().size(), 1);
		ASSERT_EQ(gameRoom_->getConnectedClientIds()[0].clientId, ClientId{"client uuid 0"});
	}

	TEST_F(GameRoomTest, receivePlayerSlot_thenSendGameLooby) {
		// Given
		auto createGameRoom = wrapperFromClient.mutable_create_game_room();
		createGameRoom->set_name("name");
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();

		auto mutablePlayerSlot = wrapperFromClient.mutable_player_slot();
		mutablePlayerSlot->set_index(0);
		mutablePlayerSlot->set_name("name 0");
		mutablePlayerSlot->set_slot_type(tp_c2s::PlayerSlot_SlotType_HUMAN);
		
		tp_s2c::Wrapper wrapperToClient;
		ClientId clientId;
		EXPECT_CALL(mockServer_, sendToClient(_, _)).WillOnce(
			[&](const ClientId& id, const google::protobuf::MessageLite& message) {
				clientId = id;
				wrapperToClient = dynamic_cast<const tp_s2c::Wrapper&>(message);
			});

		// When
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		// Then
		ASSERT_EQ(clientId, ClientId{"client uuid 0"});
		const auto& playerSlot = wrapperToClient.game_looby();
		
		assertUniquePlayerIds(playerSlot, 2);
		ASSERT_EQ(playerSlot.slots().size(), 4);
		assertEqSlot(playerSlot, 0, tp_s2c::GameLooby_SlotType_REMOTE, "name 0", false, ClientId{"client uuid 0"});
		assertEqSlot(playerSlot, 1, tp_s2c::GameLooby_SlotType_OPEN_SLOT, "", false, ClientId{""});
		assertEqSlot(playerSlot, 2, tp_s2c::GameLooby_SlotType_OPEN_SLOT, "", false, ClientId{""});
		assertEqSlot(playerSlot, 3, tp_s2c::GameLooby_SlotType_OPEN_SLOT, "", false, ClientId{""});
	}

	void addPlayerSlotFromClient(tp_c2s::PlayerSlot& playerSlot, const std::string& clientUuid, int index, const std::string& name, tp_c2s::PlayerSlot_SlotType slotType) {

	}

	TEST_F(GameRoomTest, receivePlayerSlotFromDifferentClients_thenSendGameLooby) {
		// Given
		auto createGameRoom = wrapperFromClient.mutable_create_game_room();
		createGameRoom->set_name("name");
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();

		tp_s2c::Wrapper wrapperToClient;
		ClientId clientId;
		ON_CALL(mockServer_, sendToClient(_, _)).WillByDefault(
			[&](const ClientId& id, const google::protobuf::MessageLite& message) {
			clientId = id;
			wrapperToClient = dynamic_cast<const tp_s2c::Wrapper&>(message);
		});

		// When
		auto mutablePlayerSlot = wrapperFromClient.mutable_player_slot();
		mutablePlayerSlot->set_index(0);
		mutablePlayerSlot->set_name("name 0");
		mutablePlayerSlot->set_slot_type(tp_c2s::PlayerSlot_SlotType_HUMAN);
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		mutablePlayerSlot->set_index(1);
		mutablePlayerSlot->set_name("name 1");
		mutablePlayerSlot->set_slot_type(tp_c2s::PlayerSlot_SlotType_HUMAN);
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 1"}, wrapperFromClient);

		// Then
		ASSERT_EQ(clientId, ClientId{"client uuid 0"});
		const auto& playerSlot = wrapperToClient.game_looby();

		assertUniquePlayerIds(playerSlot, 3);
		ASSERT_EQ(playerSlot.slots().size(), 4);
		assertEqSlot(playerSlot, 0, tp_s2c::GameLooby_SlotType_REMOTE, "name 0", false, ClientId{"client uuid 0"});
		assertEqSlot(playerSlot, 1, tp_s2c::GameLooby_SlotType_REMOTE, "name 1", false, ClientId{"client uuid 1"});
		assertEqSlot(playerSlot, 2, tp_s2c::GameLooby_SlotType_OPEN_SLOT, "", false, ClientId{""});
		assertEqSlot(playerSlot, 3, tp_s2c::GameLooby_SlotType_OPEN_SLOT, "", false, ClientId{""});
	}

	class LobbyReadinessTest : public GameRoomTest, public WithParamInterface<tp_c2s::PlayerSlot_SlotType> {};

	TEST_P(LobbyReadinessTest, guestLineupChangeClearsReadinessForEveryone) {
		// Given
		const ClientId host{"host"};
		const ClientId guest{"guest"};
		const ClientId other{"other"};
		wrapperFromClient.mutable_create_game_room();
		gameRoom_->receiveMessage(mockServer_, host, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_join_game_room();
		gameRoom_->receiveMessage(mockServer_, guest, wrapperFromClient);
		gameRoom_->receiveMessage(mockServer_, other, wrapperFromClient);
		wrapperFromClient.Clear();
		if (GetParam() == tp_c2s::PlayerSlot_SlotType_OPEN_SLOT) {
			wrapperFromClient.mutable_player_slot()->set_slot_type(tp_c2s::PlayerSlot_SlotType_AI);
			gameRoom_->receiveMessage(mockServer_, guest, wrapperFromClient);
			wrapperFromClient.Clear();
		}
		wrapperFromClient.mutable_set_ready()->set_ready(true);
		gameRoom_->receiveMessage(mockServer_, host, wrapperFromClient);
		gameRoom_->receiveMessage(mockServer_, other, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_player_slot()->set_slot_type(GetParam());
		EXPECT_CALL(mockServer_, sendToClient(_, _)).Times(3).WillRepeatedly(
			[](const ClientId&, const google::protobuf::MessageLite& message) {
				const auto& lobby = dynamic_cast<const tp_s2c::Wrapper&>(message).game_looby();
				ASSERT_EQ(lobby.client_ready_states_size(), 3);
				for (const auto& state : lobby.client_ready_states()) {
					EXPECT_FALSE(state.ready());
				}
			});

		// When
		gameRoom_->receiveMessage(mockServer_, guest, wrapperFromClient);
	}

	INSTANTIATE_TEST_SUITE_P(PlayerCards, LobbyReadinessTest, Values(
		tp_c2s::PlayerSlot_SlotType_HUMAN, tp_c2s::PlayerSlot_SlotType_AI, tp_c2s::PlayerSlot_SlotType_OPEN_SLOT));

	TEST_F(GameRoomTest, broadcastsConfiguredStartingLevelWhenGameStarts) {
		// Given
		auto createGameRoom = wrapperFromClient.mutable_create_game_room();
		createGameRoom->set_name("name");
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_set_game_settings()->mutable_game_rules()->mutable_default_game_rules()->set_start_level(12);
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_set_ready()->set_ready(true);
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_set_game_settings()->mutable_game_rules()->mutable_default_game_rules()->set_start_level(23);
		EXPECT_CALL(mockServer_, sendToClient(_, _)).Times(0);
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		Mock::VerifyAndClearExpectations(&mockServer_);
		wrapperFromClient.Clear();
		auto startGame = wrapperFromClient.mutable_start_game();
		startGame->set_ready(true);
		startGame->mutable_game_rules()->mutable_default_game_rules()->set_start_level(34);
		tp_s2c::Wrapper sentWrapper;
		EXPECT_CALL(mockServer_, sendToClient(ClientId{"client uuid 0"}, _)).WillOnce(
			[&](const ClientId&, const google::protobuf::MessageLite& message) {
				sentWrapper = dynamic_cast<const tp_s2c::Wrapper&>(message);
			});

		// When
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		// Then
		ASSERT_TRUE(sentWrapper.has_create_game());
		ASSERT_TRUE(sentWrapper.create_game().game_rules().has_default_game_rules());
		const auto& rules = sentWrapper.create_game().game_rules().default_game_rules();
		EXPECT_EQ(rules.start_level(), 12);
		EXPECT_EQ(rules.lines_per_level(), 10);
		EXPECT_EQ(rules.max_level(), 40);
	}

	TEST_F(GameRoomTest, broadcastsUnpauseToAllClients) {
		// Given
		auto createGameRoom = wrapperFromClient.mutable_create_game_room();
		createGameRoom->set_name("name");
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);
		wrapperFromClient.Clear();
		wrapperFromClient.mutable_join_game_room();
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 1"}, wrapperFromClient);
		wrapperFromClient.Clear();
		gameRoom_->sendPause(mockServer_, true);

		tp_s2c::Wrapper firstClientWrapper;
		tp_s2c::Wrapper secondClientWrapper;
		EXPECT_CALL(mockServer_, sendToClient(ClientId{"client uuid 0"}, _)).WillOnce(
			[&](const ClientId&, const google::protobuf::MessageLite& message) {
				firstClientWrapper = dynamic_cast<const tp_s2c::Wrapper&>(message);
			});
		EXPECT_CALL(mockServer_, sendToClient(ClientId{"client uuid 1"}, _)).WillOnce(
			[&](const ClientId&, const google::protobuf::MessageLite& message) {
				secondClientWrapper = dynamic_cast<const tp_s2c::Wrapper&>(message);
			});
		wrapperFromClient.mutable_game_command()->set_pause(false);

		// When
		gameRoom_->receiveMessage(mockServer_, ClientId{"client uuid 0"}, wrapperFromClient);

		// Then
		EXPECT_FALSE(gameRoom_->isPaused());
		ASSERT_TRUE(firstClientWrapper.has_game_command());
		EXPECT_FALSE(firstClientWrapper.game_command().pause());
		ASSERT_TRUE(secondClientWrapper.has_game_command());
		EXPECT_FALSE(secondClientWrapper.game_command().pause());
	}

}
