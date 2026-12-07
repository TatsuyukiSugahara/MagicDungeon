#include "stdafx.h"
#include "DungeonStates.h"
#include "MagicDungeon/Data/DungeonData.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/UI/MagicDungeonScreens.h"
#include "Core/AppHost.h"
#include "Rendering/Pipeline/Passes/ShadowPass.h"
#include <string>

namespace app
{
	namespace md
	{
		namespace
		{
			/** 読む前にロード画面を見せるフレーム数(同期で読む間は画面が止まるので、先に 1 枚描かせる) */
			static constexpr int LOADING_WAIT_FRAME_COUNT = 5;

			/** どのダンジョンを読むか(03 §1) */
			static const char* DUNGEON_LIST_PATH = "Assets/MagicDungeon/Dungeons/DungeonList.json";

			/** スティック上下をカーソル移動として拾うしきい値 */
			static constexpr float STICK_EDGE = 0.5f;


			/**
			 * 影を落とす範囲の中心を主人公に合わせる(影の範囲は MagicDungeonModule のプリセットで狭めてある)。
			 * 影の行列はメインスレッドの描画の組み立てで作られるので、メインスレッドのここから書く。
			 */
			void FollowShadowCenter(const aq::math::Vector3& center)
			{
				if (!aq::AppHost::IsAvailable()) { return; }

				auto* pipeline = aq::AppHost::Get().GetRenderer().GetPipeline();
				if (pipeline == nullptr) { return; }

				auto* shadowPass = pipeline->Find<aq::rendering::ShadowPass>();
				if (shadowPass == nullptr || shadowPass->GetShadowRenderer() == nullptr) { return; }

				shadowPass->GetShadowRenderer()->SetSceneCenter(center);
			}
		}


		/**
		 * タイトル
		 */
		void TitleState::OnEnter(DungeonFlow& flow)
		{
			// 前のワールドが残っていれば壊す(02 §2・§8.3)。
			flow.DestroyWorld();
		}


		void TitleState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			if (!GameInput::Get().IsTriggered(GameAction::Confirm)) { return; }

			aq::ui::UIContext::Get().Screens().Replace(SCREEN_LOADING);
			flow.ChangeState(std::make_unique<LoadingState>());
		}


		/************************************/




		/**
		 * ローディング
		 */
		void LoadingState::OnEnter(DungeonFlow& flow)
		{
			// 前のワールドが残っていれば壊す(02 §2・§8.3)。「もう一度」はここで作り直しになる。
			flow.DestroyWorld();
			frameCount_ = 0;
		}


		void LoadingState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			if (++frameCount_ < LOADING_WAIT_FRAME_COUNT) { return; }

			auto& screens = aq::ui::UIContext::Get().Screens();

			// P1 はダンジョンの JSON だけを、メインスレッドで同期で読む(小さいので待ちは短い)。
			// TODO(P2): データ JSON が増えたら ThreadPool のジョブで読み、終わるまでロード画面を描き続ける(02 §8.1)。
			std::string dungeonPath;
			std::string error;
			auto        dungeon = std::make_shared<DungeonData>();
			if (!LoadDungeonListStart(DUNGEON_LIST_PATH, dungeonPath, error)
			 || !LoadDungeonData(dungeonPath, *dungeon, error)) {
				// 読めなければタイトルへ戻す(その場で止めない。03 §1)。書式は固定(05)。
				aq::StartupMarkf("[md] dungeon load error: %s", error.c_str());
				screens.Replace(SCREEN_TITLE);
				flow.ChangeState(std::make_unique<TitleState>());
				return;
			}

			flow.CreateWorld(dungeon);

			screens.Replace(SCREEN_HUD);
			flow.ChangeState(std::make_unique<InGameState>());
		}


		/************************************/




		/**
		 * インゲーム
		 */
		void InGameState::OnEnter(DungeonFlow& flow)
		{
			flow.SetGameplayPaused(false);
		}


		void InGameState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			// このフレームの System はすべて終わっているので、結果欄を読んでも書き換わらない(02 §0)。
			auto&       context = aq::ecs::EntityContext::Get();
			const auto* session = context.GetSingletonComponent<const ecs::DungeonSessionComponent>();
			const auto* result  = context.GetSingletonComponent<const ecs::DungeonResultComponent>();

			if (session != nullptr) {
				if (const auto* transform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle)) {
					FollowShadowCenter(transform->position);
				}
			}

			if (result == nullptr) { return; }

			auto& screens = aq::ui::UIContext::Get().Screens();
			switch (result->result) {
			case ecs::DungeonResult::Cleared:
				// 自動確認用。書式は固定(05)。
				aq::StartupMark("[md] result: Cleared");
				screens.Replace(SCREEN_CLEAR);
				flow.ChangeState(std::make_unique<ClearState>());
				break;
			case ecs::DungeonResult::Dead:
				// P2 の PlayerHealthSystem が書く。P1 では来ない。
				aq::StartupMark("[md] result: Dead");
				screens.Replace(SCREEN_GAMEOVER);
				flow.ChangeState(std::make_unique<GameOverState>());
				break;
			case ecs::DungeonResult::None:
			default:
				break;
			}
		}


		/************************************/




		/**
		 * クリアとゲームオーバー共通の選択
		 */
		void ResultMenuState::OnEnter(DungeonFlow& flow)
		{
			// System は結果欄を見て止まっているが、一時停止も立てておく(02 §2)。
			flow.SetGameplayPaused(true);

			// 画面側も OnEnter で先頭の項目を選んだ見た目にする。
			cursor_     = 0;
			prevStickY_ = 0.0f;
		}


		void ResultMenuState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			auto& input = GameInput::Get();

			// カーソル移動: W/S・D-Pad 上下のトリガ + 左スティック上下のエッジ検出(AquaDash のリザルトと同じ)。
			int move = 0;
			if (input.IsTriggered(GameAction::MoveBackward)) { move = +1; }
			if (input.IsTriggered(GameAction::MoveForward))  { move = -1; }

			const float stickY = input.GetStick(GameAction::Move).y;
			if (prevStickY_ < STICK_EDGE && stickY >= STICK_EDGE) {
				move = -1;   // 上入力
			} else if (prevStickY_ > -STICK_EDGE && stickY <= -STICK_EDGE) {
				move = +1;   // 下入力
			}
			prevStickY_ = stickY;

			auto& screens = aq::ui::UIContext::Get().Screens();

			if (move != 0) {
				cursor_ = (cursor_ + move + RESULT_MENU_COUNT) % RESULT_MENU_COUNT;
				// Top が結果画面でない(Replace の反映待ち)ときは dynamic_cast が null になるので何もしない。
				if (auto* screen = dynamic_cast<ResultMenuScreen*>(screens.Top())) {
					screen->SetCursor(cursor_);
				}
			}

			if (!GameInput::Get().IsTriggered(GameAction::Confirm)) { return; }

			if (cursor_ == MENU_RETRY) {
				// 「もう一度」: ローディングからやり直す(ワールドは作り直す方針。02 §2)。
				screens.Replace(SCREEN_LOADING);
				flow.ChangeState(std::make_unique<LoadingState>());
			} else {
				screens.Replace(SCREEN_TITLE);
				flow.ChangeState(std::make_unique<TitleState>());
			}
		}
	}
}
