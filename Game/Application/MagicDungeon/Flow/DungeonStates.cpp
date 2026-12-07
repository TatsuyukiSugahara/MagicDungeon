#include "stdafx.h"
#include "DungeonStates.h"
#include "MagicDungeon/Data/DungeonData.h"
#include "MagicDungeon/Data/EnemyTable.h"
#include "MagicDungeon/Data/GrowthTable.h"
#include "MagicDungeon/ECS/CombatComponents.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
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

			/** 敵表と成長表(03 §1) */
			static const char* ENEMY_TABLE_PATH  = "Assets/MagicDungeon/Data/Enemy.json";
			static const char* GROWTH_TABLE_PATH = "Assets/MagicDungeon/Data/Growth.json";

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


			/**
			 * ワールドの点を、camera の行列で画面の割合(左上 (0, 0)・右下 (1, 1))へ写す。
			 * カメラの後ろにある点は false(出さない)。
			 */
			bool ProjectToViewport(const aq::Camera& camera, const aq::math::Vector3& world, float& outU, float& outV)
			{
				const aq::math::Vector4 clip = camera.WorldToClip(world);
				if (clip.w <= 1.0e-4f) { return false; }

				// クリップ座標 → NDC(-1〜1、上が +1)→ 画面の割合(下が +)。UI のキャンバスは画面全体に引き伸ばされる
				// (UIBatchRenderer の ToNDC の逆)ので、割合にキャンバスの解像度を掛ければキャンバスの座標になる。
				const float ndcX = clip.x / clip.w;
				const float ndcY = clip.y / clip.w;
				outU = ndcX * 0.5f + 0.5f;
				outV = 0.5f - ndcY * 0.5f;
				return true;
			}


			/**
			 * HUD に HP と頭上の文字を渡す(02 §7。画面クラスは ECS を読まない)。
			 * 頭上の文字は、メインカメラを写した Camera に Update() を呼んで、このフレームのカメラ位置の行列で投影する
			 * (メインカメラの行列は CameraManager::UpdateAll まで 1 フレーム前のまま。04 §2)。
			 */
			void UpdateHud(HudScreen& hud, const ecs::DungeonSessionComponent& session)
			{
				auto& context = aq::ecs::EntityContext::Get();

				if (const auto* stats = context.GetComponent<ecs::PlayerStatsComponent>(session.playerHandle)) {
					hud.SetHud(stats->hp, stats->maxHp);
				}

				HudFloatingText texts[HUD_FLOATING_TEXT_COUNT];
				int             count = 0;

				const aq::Camera* mainCamera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (mainCamera != nullptr) {
					aq::Camera camera = *mainCamera;
					camera.Update();

					aq::ecs::Foreach<ecs::FloatingTextComponent>([&](const aq::ecs::Entity&, ecs::FloatingTextComponent* text)
						{
							if (count >= HUD_FLOATING_TEXT_COUNT || text->destroyRequested) { return; }

							HudFloatingText& item = texts[count];
							if (!ProjectToViewport(camera, text->position, item.u, item.v)) { return; }
							item.value = text->value;
							item.alpha = text->remaining / ecs::FLOATING_TEXT_LIFETIME;
							++count;
						});
				}
				hud.SetFloatingTexts(texts, count);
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

			// DungeonList → ダンジョン → Enemy.json → Growth.json を、メインスレッドで同期で読む(小さいので待ちは短い)。
			// TODO: データ JSON が増えたら ThreadPool のジョブで読み、終わるまでロード画面を描き続ける(02 §8.1)。
			std::string dungeonPath;
			std::string error;
			auto        dungeon    = std::make_shared<DungeonData>();
			auto        enemyTable = std::make_shared<EnemyTable>();
			auto        growth     = std::make_shared<GrowthTable>();
			bool        loaded     = LoadDungeonListStart(DUNGEON_LIST_PATH, dungeonPath, error)
			                      && LoadDungeonData(dungeonPath, *dungeon, error)
			                      && LoadEnemyTable(ENEMY_TABLE_PATH, *enemyTable, error)
			                      && LoadGrowthTable(GROWTH_TABLE_PATH, *growth, error);

			// ダンジョンの敵の種類が敵表にあるか(03 §1「ID が見つからない」は読み込みエラー)。
			if (loaded) {
				for (size_t i = 0; i < dungeon->enemies.size(); ++i) {
					if (enemyTable->Find(dungeon->enemies[i].type) != nullptr) { continue; }
					error  = dungeonPath + ": enemies[" + std::to_string(i) + "].type: 敵の種類 '" + dungeon->enemies[i].type
					       + "' が " + ENEMY_TABLE_PATH + " に無い";
					loaded = false;
					break;
				}
			}

			if (!loaded) {
				// 読めなければタイトルへ戻す(その場で止めない。03 §1)。書式は固定(05)。
				aq::StartupMarkf("[md] dungeon load error: %s", error.c_str());
				screens.Replace(SCREEN_TITLE);
				flow.ChangeState(std::make_unique<TitleState>());
				return;
			}

			flow.CreateWorld(dungeon, enemyTable, growth);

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

			auto& screens = aq::ui::UIContext::Get().Screens();

			// HUD(Top が HUD でない間 = Replace の反映待ちは dynamic_cast が null になるので何もしない)。
			if (session != nullptr) {
				if (auto* hud = dynamic_cast<HudScreen*>(screens.Top())) {
					UpdateHud(*hud, *session);
				}
			}

			if (result == nullptr) { return; }

			switch (result->result) {
			case ecs::DungeonResult::Cleared:
				// 自動確認用。書式は固定(05)。
				aq::StartupMark("[md] result: Cleared");
				screens.Replace(SCREEN_CLEAR);
				flow.ChangeState(std::make_unique<ClearState>());
				break;
			case ecs::DungeonResult::Dead:
				// PlayerHealthSystem が書く。自動確認用。書式は固定(05)。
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
