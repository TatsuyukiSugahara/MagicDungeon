#include "stdafx.h"
#include "DungeonStates.h"
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/GrowthTable.h"
#include "Data/MagicTable.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/Interaction.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Magic.h"
#include "Rules/Growth.h"
#include "UI/MagicDungeonScreens.h"
#include "Core/AppHost.h"
#include "Rendering/Pipeline/Passes/ShadowPass.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace app
{
	namespace md
	{
		namespace
		{
			/** 読む前にロード画面を見せるフレーム数(同期で読む間は画面が止まるので、先に 1 枚描かせる) */
			static constexpr int32_t LOADING_WAIT_FRAME_COUNT = 5;

			/** 先読みする絵のアセットの種類(09 §11.2) */
			enum class ArtKind : uint8_t
			{
				Mesh,      // OBJ(MeshResource)
				Texture,   // PNG(GPUResource)
				Particle,  // .particle(ParticleSystemData。松明の炎。09 §11.9)
			};

			struct ArtEntry
			{
				const char* path;
				ArtKind     kind;
			};

			/**
			 * ワールドを作る前に読んでおく絵のアセット(床・壁・天井・松明・がれき・宝箱・扉・階段)。
			 * DungeonFlow::CreateWorld が登録するメッシュ(md_floor_N / md_wall_N / md_ceiling)と松明(09 §11.9)のファイルと同じにすること
			 */
			static constexpr ArtEntry ART_TABLE[] = {
				{ "Assets/MagicDungeon/Art/md_floor.obj",    ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_box_uv.obj",   ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_floor_0.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_0_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_0_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch.obj",            ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_torch.png",            ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch_n.png",          ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch_flame.particle", ArtKind::Particle },
				{ "Assets/MagicDungeon/Art/md_rubble_0.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble_1.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble_2.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble.png",           ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_rubble_n.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_rubble_mr.png",        ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_body.obj",       ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_chest_lid.obj",        ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_chest.png",            ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_n.png",          ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_mr.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_stairs.obj",           ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_stairs.png",           ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_stairs_n.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_door.png",             ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_door_n.png",           ArtKind::Texture },
			};
			static constexpr uint32_t ART_COUNT = static_cast<uint32_t>(sizeof(ART_TABLE) / sizeof(ART_TABLE[0]));

			/** どのダンジョンを読むか(03 §1) */
			static const char* DUNGEON_LIST_PATH = "Assets/MagicDungeon/Dungeons/DungeonList.json";

			/** 敵表・成長表・魔法表・相性表(03 §1) */
			static const char* ENEMY_TABLE_PATH     = "Assets/MagicDungeon/Data/Enemy.json";
			static const char* GROWTH_TABLE_PATH    = "Assets/MagicDungeon/Data/Growth.json";
			static const char* MAGIC_TABLE_PATH     = "Assets/MagicDungeon/Data/Magic.json";
			static const char* ATTRIBUTE_TABLE_PATH = "Assets/MagicDungeon/Data/Attribute.json";

			/** 宝箱・階段の頭上の操作ガイドの動作名(11 §14。ボタンの絵は GameAction から引く) */
			static const char* PROMPT_OPEN_CHEST = "長押しで開ける";
			static const char* PROMPT_STAIRS     = "降りる";

			/** 長押しゲージと頭上の操作ガイドを置く高さ: 宝箱・階段の位置からの上向きのずれ [m](10 §4) */
			static constexpr float CHEST_GAUGE_HEIGHT = 1.2f;

			/** 階段の頭上の操作ガイドを置く高さ [m]。階段の上にはプレイヤーが立つので、頭より上に出す(11 §14) */
			static constexpr float STAIRS_PROMPT_HEIGHT = 1.9f;

			/** スティック上下をカーソル移動として拾うしきい値 */
			static constexpr float STICK_EDGE = 0.5f;

			/** 通知欄の 1 行が消えるまでの時間 [秒](04 §2) */
			static constexpr float NOTIFICATION_LIFETIME = 4.0f;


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
			 * HUD のスロット欄に渡す値を作る(04 §2)。魔法名・属性色(Attribute.json の colors)・再使用待ちの残り・MP が足りないか
			 */
			void BuildHudSlots(const rules::MagicInventory& inventory, const MagicTable& magicTable,
			                   const AttributeTable* attributeTable, const std::vector<Attribute>& magicAttributes,
			                   const int32_t mp, HudSlot (&slots)[HUD_SLOT_COUNT])
			{
				for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
					HudSlot& slot = slots[i];
					slot = HudSlot();

					const int32_t magicIndex = (i < rules::MAGIC_SLOT_COUNT) ? inventory.slots[i] : -1;
					if (magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable.magics.size())) { continue; }

					const MagicDef& def        = magicTable.magics[static_cast<uint32_t>(magicIndex)];
					const int32_t       ownedIndex = rules::FindOwned(inventory, magicIndex);
					const Attribute attribute  = (magicIndex < static_cast<int32_t>(magicAttributes.size()))
					                           ? magicAttributes[static_cast<uint32_t>(magicIndex)]
					                           : Attribute::None;
					slot.hasMagic = true;
					slot.name     = def.name;
					slot.iconIndex = MagicIconIndex(def.id);
					slot.color    = ecs::GetAttributeColor(attributeTable, attribute);
					slot.cooldown = (ownedIndex >= 0) ? inventory.cooldown[ownedIndex] : 0.0f;
					slot.lackMp   = mp < static_cast<int32_t>(std::lround(def.mpCost));
				}
			}


			/** 魔法の添字から属性色を引く */
			aq::math::Vector4 MagicColor(const ecs::DungeonSessionComponent& session, const int32_t magicIndex)
			{
				const Attribute attribute = (magicIndex >= 0 && magicIndex < static_cast<int32_t>(session.magicAttributes.size()))
				                          ? session.magicAttributes[static_cast<uint32_t>(magicIndex)]
				                          : Attribute::None;
				return ecs::GetAttributeColor(session.attributeTable.get(), attribute);
			}


			/** 魔法の属性の表示名(詳細欄用。Magic.json の attribute) */
			const char* AttributeLabel(const std::string& attribute)
			{
				if (attribute == "Fire")    { return "炎"; }
				if (attribute == "Wind")    { return "風"; }
				if (attribute == "Ice")     { return "氷"; }
				if (attribute == "Thunder") { return "雷"; }
				if (attribute == "Light")   { return "光"; }
				if (attribute == "Dark")    { return "闇"; }
				return "";
			}


			/**
			 * 魔法メニューに渡す状態を作る(04 §3。見た目は 11 §11.4)。スロット欄・所持魔法欄はアイコンの番号、
			 * 所持魔法欄はさらに入っているスロットの番号。カーソルの魔法の名前・属性・MP・威力・再使用時間を詳細として渡す
			 */
			void BuildMagicMenuView(const rules::MagicInventory& inventory, const ecs::DungeonSessionComponent& session,
			                        const int32_t focus, const int32_t slotCursor, const int32_t ownedCursor, MagicMenuView& view)
			{
				const MagicTable& table = *session.magicTable;
				const int32_t     count = static_cast<int32_t>(table.magics.size());

				for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
					const int32_t magicIndex = inventory.slots[i];
					view.slotIcons[i] = (magicIndex >= 0 && magicIndex < count) ? MagicIconIndex(table.magics[static_cast<uint32_t>(magicIndex)].id) : -1;
				}

				view.ownedCount = static_cast<uint8_t>(inventory.ownedCount);
				for (int32_t i = 0; i < inventory.ownedCount && i < MAGIC_MENU_OWNED_COUNT; ++i) {
					const int32_t magicIndex = inventory.owned[i];
					view.ownedIcons[i] = (magicIndex >= 0 && magicIndex < count) ? MagicIconIndex(table.magics[static_cast<uint32_t>(magicIndex)].id) : -1;
					view.ownedSlots[i] = 0;
					for (int32_t s = 0; s < HUD_SLOT_COUNT; ++s) {
						if (inventory.slots[s] == magicIndex) { view.ownedSlots[i] = static_cast<uint8_t>(s + 1); }
					}
				}

				view.focus       = static_cast<uint8_t>(focus);
				view.slotCursor  = static_cast<uint8_t>(slotCursor);
				view.ownedCursor = static_cast<uint8_t>(ownedCursor);

				// 詳細: 操作中の欄のカーソルの魔法
				int32_t cursorMagic = -1;
				if (focus == MAGIC_MENU_FOCUS_SLOTS) {
					if (slotCursor >= 0 && slotCursor < HUD_SLOT_COUNT) { cursorMagic = inventory.slots[slotCursor]; }
				} else if (ownedCursor >= 0 && ownedCursor < inventory.ownedCount) {
					cursorMagic = inventory.owned[ownedCursor];
				}
				if (cursorMagic < 0 || cursorMagic >= count) {
					view.detailName  = "空きスロット";
					view.detailInfo.clear();
					view.detailColor = { 0.6f, 0.6f, 0.6f, 1.0f };
					return;
				}
				const MagicDef& def = table.magics[static_cast<uint32_t>(cursorMagic)];
				char buffer[96];
				std::snprintf(buffer, sizeof(buffer), "%s   MP %d   威力 %d   再使用 %.1f 秒", AttributeLabel(def.attribute),
				              static_cast<int32_t>(std::lround(def.mpCost)), static_cast<int32_t>(std::lround(def.power)), def.cooldown);
				view.detailName  = def.name;
				view.detailInfo  = buffer;
				view.detailColor = MagicColor(session, cursorMagic);
			}


			/**
			 * HUD に Lv・HP・MP・経験値・スロット欄・画面下の案内と頭上の文字を渡す(02 §7。画面クラスは ECS を読まない)。
			 * 頭上の文字は、メインカメラを写した Camera に Update() を呼んで、このフレームのカメラ位置の行列で投影する
			 * (メインカメラの行列は CameraManager::UpdateAll まで 1 フレーム前のまま。04 §2)。
			 * 宝箱の長押しゲージは、届く宝箱を数えている間だけ宝箱の上に出す。魔法メニューかゲーム終了の確認を開いている間(paused)は
			 * 隠す(10 §2.3・11 §4.3)。gaugeDt は波ゲージの時間と遅れて減る分を進める秒数(ゲームを止めている間は 0。11 §4.3)。
			 */
			void UpdateHud(HudScreen& hud, const ecs::DungeonSessionComponent& session, const bool paused, const float gaugeDt)
			{
				auto& context = aq::ecs::EntityContext::Get();

				const auto* stats = context.GetComponent<ecs::PlayerStatsComponent>(session.playerHandle);
				if (stats != nullptr) {
					HudStatus status;
					status.level = stats->level;
					status.hp    = stats->hp;
					status.maxHp = stats->maxHp;
					status.mp    = stats->mp;
					status.maxMp = stats->maxMp;
					status.mpCarry = stats->mpRegenCarry;
					status.exp   = stats->exp;
					// 最大レベルでは必要量を出さない(0 で「MAX」。nextExp(maxLevel) は使わない。03 §3)。
					status.nextExp = (session.growth && stats->level < session.growth->maxLevel)
					               ? rules::NextExp(stats->level, *session.growth)
					               : 0;
					hud.SetHud(status);
				}
				hud.Tick(gaugeDt);

				// スロット欄(04 §2)。
				const auto* magicInventory = context.GetComponent<ecs::MagicInventoryComponent>(session.playerHandle);
				if (magicInventory != nullptr && stats != nullptr && session.magicTable) {
					HudSlot slots[HUD_SLOT_COUNT];
					BuildHudSlots(magicInventory->inventory, *session.magicTable, session.attributeTable.get(),
					              session.magicAttributes, stats->mp, slots);
					hud.SetSlots(slots, magicInventory->inventory.selectedSlot);
				}

				// 頭上の操作ガイド。InteractSystem と同じ条件(ecs::FindInteractTarget)で、調べる入力が何に効くかを、対象の上に出す(11 §14)。
				const char*           prompt         = "";
				GameAction            promptAction   = GameAction::Confirm;
				aq::math::Vector3     promptPosition = { 0.0f, 0.0f, 0.0f };
				aq::ecs::EntityHandle gaugeChest;
				if (const auto* transform = context.GetComponent<aq::ecs::TransformComponent>(session.playerHandle)) {
					const ecs::InteractQuery query = ecs::FindInteractTarget(session, transform->position.x, transform->position.z);
					if (query.target == ecs::InteractTarget::Chest) {
						prompt       = PROMPT_OPEN_CHEST;
						promptAction = GameAction::OpenChest;
						gaugeChest   = query.chest;
					} else if (query.target == ecs::InteractTarget::Stairs) {
						prompt       = PROMPT_STAIRS;
						promptAction = GameAction::Confirm;
					}
					promptPosition    = query.position;
					promptPosition.y += (query.target == ecs::InteractTarget::Stairs) ? STAIRS_PROMPT_HEIGHT : CHEST_GAUGE_HEIGHT;
				}
				bool promptVisible = false;

				HudFloatingText texts[HUD_FLOATING_TEXT_COUNT];
				int32_t             count = 0;

				bool gaugeVisible = false;

				const aq::Camera* mainCamera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (mainCamera != nullptr) {
					aq::Camera camera = *mainCamera;
					camera.Update();

					// 頭上の操作ガイド。メニューを開いている間(paused)は出さない。
					if (!paused && prompt[0] != '\0') {
						float u = 0.0f;
						float v = 0.0f;
						if (ProjectToViewport(camera, promptPosition, u, v)) {
							hud.SetActionPrompt(true, u, v, promptAction, prompt);
							promptVisible = true;
						}
					}

					// 宝箱の長押しゲージ(操作ガイドのボタンの周りに重なる)。数えている宝箱が、今届いている宝箱のときだけ出す(InteractSystem の状態を読むだけ)。
					const auto* interact = context.GetComponent<ecs::InteractComponent>(session.playerHandle);
					if (!paused && interact != nullptr && context.IsValid(gaugeChest)
					    && interact->chestHoldTime > 0.0f && interact->chestHoldTarget == gaugeChest) {
						if (const auto* chestTransform = context.GetComponent<aq::ecs::TransformComponent>(gaugeChest)) {
							aq::math::Vector3 gaugePosition = chestTransform->position;
							gaugePosition.y += CHEST_GAUGE_HEIGHT;

							float u = 0.0f;
							float v = 0.0f;
							if (ProjectToViewport(camera, gaugePosition, u, v)) {
								hud.SetChestGauge(true, u, v, interact->chestHoldTime / ecs::CHEST_HOLD_SECONDS);
								gaugeVisible = true;
							}
						}
					}

					aq::ecs::Foreach<ecs::FloatingTextComponent>([&](const aq::ecs::Entity&, ecs::FloatingTextComponent* text)
						{
							if (count >= HUD_FLOATING_TEXT_COUNT || text->destroyRequested) { return; }

							HudFloatingText& item = texts[count];
							if (!ProjectToViewport(camera, text->position, item.u, item.v)) { return; }
							item.text  = text->text;
							item.color = text->color;
							item.alpha = text->remaining / ecs::FLOATING_TEXT_LIFETIME;
							++count;
						});
				}
				hud.SetFloatingTexts(texts, count);
				if (!gaugeVisible) { hud.SetChestGauge(false, 0.0f, 0.0f, 0.0f); }
				if (!promptVisible) { hud.SetActionPrompt(false, 0.0f, 0.0f, GameAction::Confirm, ""); }
			}
		}


		/**
		 * タイトル
		 */
		void TitleState::OnEnter(DungeonFlow& flow)
		{
			// 前のワールドが残っていれば壊す(02 §2・§8.3)。
			flow.DestroyWorld();
			quitConfirm_.Reset();
		}


		void TitleState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			// 画面の入りを始める(11 §16.4.4)。Replace の反映待ち・終了確認の間は Top が別の画面なので、Top がタイトルのフレームに毎回呼ぶ
			// (SetReady は 2 回目以降何もしない)。3D はまだ無い(T1)。
			if (auto* title = dynamic_cast<TitleScreen*>(aq::ui::UIContext::Get().Screens().Top())) { title->SetReady(false); }

			// ゲーム終了の確認を扱ったフレームは、決定入力でゲームを始めない(「いいえ」を決めた Confirm など。11 §6.1)。
			if (quitConfirm_.Update(true, nullptr)) { return; }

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
			waitingFx_  = false;
			dungeon_.reset();
			enemyTable_.reset();
			growth_.reset();
			magicTable_.reset();
			attributeTable_.reset();
			fxResources_.clear();
			fxFiles_.clear();
			artResources_.clear();
		}


		void LoadingState::OnUpdate(DungeonFlow& flow, const float /*dt*/)
		{
			if (++frameCount_ < LOADING_WAIT_FRAME_COUNT) { return; }

			auto& screens = aq::ui::UIContext::Get().Screens();

			// 魔法のエフェクトの .particle(07 D-9)と絵のアセット(09 §11.2)の読み込みを待っている。1 つでも失敗したらエラーでタイトルへ戻す。
			if (waitingFx_) {
				bool allCompleted = true;
				for (uint32_t i = 0; i < fxResources_.size(); ++i) {
					if (!fxResources_[i] || fxResources_[i]->IsFailed()) {
						aq::StartupMarkf("[md] dungeon load error: %s: fx.file: 読み込めません", fxFiles_[i].c_str());
						waitingFx_ = false;
						screens.Replace(SCREEN_TITLE);
						flow.ChangeState(std::make_unique<TitleState>());
						return;
					}
					if (!fxResources_[i]->IsCompleted()) { allCompleted = false; }
				}

				// 絵のアセット(床・壁・天井の OBJ・PNG。09 §11.2)。fx と同じく、1 つでも失敗したらエラーでタイトルへ戻す
				for (uint32_t i = 0; i < artResources_.size(); ++i) {
					if (!artResources_[i] || artResources_[i]->IsFailed()) {
						aq::StartupMarkf("[md] dungeon load error: %s: art: 読み込めません", ART_TABLE[i].path);
						waitingFx_ = false;
						artResources_.clear();
						screens.Replace(SCREEN_TITLE);
						flow.ChangeState(std::make_unique<TitleState>());
						return;
					}
					if (!artResources_[i]->IsCompleted()) { allCompleted = false; }
				}
				if (!allCompleted) { return; }

				waitingFx_ = false;
				aq::StartupMarkf("[md] art: loaded=%d", static_cast<int32_t>(artResources_.size()));
				flow.CreateWorld(dungeon_, enemyTable_, growth_, magicTable_, attributeTable_, fxResources_, artResources_);
				screens.Replace(SCREEN_HUD);
				flow.ChangeState(std::make_unique<InGameState>());
				return;
			}

			// DungeonList → ダンジョン → Enemy.json → Growth.json → Magic.json → Attribute.json を、メインスレッドで同期で読む
			// (小さいので待ちは短い)。
			// TODO: データ JSON が増えたら ThreadPool のジョブで読み、終わるまでロード画面を描き続ける(02 §8.1)。
			std::string dungeonPath;
			std::string error;
			auto        dungeon        = std::make_shared<DungeonData>();
			auto        enemyTable     = std::make_shared<EnemyTable>();
			auto        growth         = std::make_shared<GrowthTable>();
			auto        magicTable     = std::make_shared<MagicTable>();
			auto        attributeTable = std::make_shared<AttributeTable>();
			bool        loaded         = LoadDungeonListStart(DUNGEON_LIST_PATH, dungeonPath, error)
			                          && LoadDungeonData(dungeonPath, *dungeon, error)
			                          && LoadEnemyTable(ENEMY_TABLE_PATH, *enemyTable, error)
			                          && LoadGrowthTable(GROWTH_TABLE_PATH, *growth, error)
			                          && LoadMagicTable(MAGIC_TABLE_PATH, *magicTable, error)
			                          && LoadAttributeTable(ATTRIBUTE_TABLE_PATH, *attributeTable, error);

			// 敵と魔法の属性の文字列が属性として解けるか(解けなければ読み込みエラー。作成時にも同じ ParseAttribute で解く)。
			if (loaded) {
				for (uint32_t i = 0; i < enemyTable->enemies.size(); ++i) {
					Attribute attribute = Attribute::None;
					if (ParseAttribute(enemyTable->enemies[i].attribute, attribute)) { continue; }
					error  = std::string(ENEMY_TABLE_PATH) + ": enemies[" + std::to_string(i) + "].attribute: 知らない属性 '"
					       + enemyTable->enemies[i].attribute + "'";
					loaded = false;
					break;
				}
			}
			if (loaded) {
				for (uint32_t i = 0; i < magicTable->magics.size(); ++i) {
					Attribute attribute = Attribute::None;
					if (ParseAttribute(magicTable->magics[i].attribute, attribute)) { continue; }
					error  = std::string(MAGIC_TABLE_PATH) + ": magics[" + std::to_string(i) + "].attribute: 知らない属性 '"
					       + magicTable->magics[i].attribute + "'";
					loaded = false;
					break;
				}
			}

			// ダンジョンの敵の種類が敵表にあるか(03 §1「ID が見つからない」は読み込みエラー)。
			if (loaded) {
				for (uint32_t i = 0; i < dungeon->enemies.size(); ++i) {
					if (enemyTable->Find(dungeon->enemies[i].type) != nullptr) { continue; }
					error  = dungeonPath + ": enemies[" + std::to_string(i) + "].type: 敵の種類 '" + dungeon->enemies[i].type
					       + "' が " + ENEMY_TABLE_PATH + " に無い";
					loaded = false;
					break;
				}
			}

			// 宝箱の中身の魔法が魔法表にあるか(敵の種類と同じく、見つからなければ読み込みエラー)。
			if (loaded) {
				for (uint32_t i = 0; i < dungeon->chests.size(); ++i) {
					if (magicTable->IndexOf(dungeon->chests[i].magic) >= 0) { continue; }
					error  = dungeonPath + ": chests[" + std::to_string(i) + "].magic: 魔法 '" + dungeon->chests[i].magic
					       + "' が " + MAGIC_TABLE_PATH + " に無い";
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

			// 魔法のエフェクトの .particle を先読みする(07 D-9)。ファイルが無い・読めないときは、待っている間の確認でエラーにする。
			fxFiles_.clear();
			fxResources_.clear();
			// 重複を除いて一覧に積み、読み込みを始める(魔法・敵・主人公の物理攻撃の fx で共通)
			const auto preloadFx = [this](const FxDef& fx) {
				if (!fx.IsSet()) { return; }
				if (std::find(fxFiles_.begin(), fxFiles_.end(), fx.file) != fxFiles_.end()) { return; }
				fxFiles_.push_back(fx.file);
				fxResources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::ParticleSystemData>(fx.file.c_str()));
			};
			for (const MagicDef& magic : magicTable->magics) {
				for (const FxDef* fx : { &magic.fx.cast, &magic.fx.body, &magic.fx.hit, &magic.fx.area }) { preloadFx(*fx); }
			}
			// 敵(被弾・ガード・撃破・予備動作・攻撃。08 §4)と主人公の物理攻撃(振り)
			for (const EnemyDef& enemy : enemyTable->enemies) {
				for (const FxDef* fx : { &enemy.fx.hit, &enemy.fx.guard, &enemy.fx.defeat, &enemy.fx.windup, &enemy.fx.attack }) { preloadFx(*fx); }
			}
			preloadFx(growth->melee.fx.swing);
			// 絵のアセット(床・壁・天井・松明・がれき・宝箱・扉・階段。09 §11.2・§11.9)の読み込みも同時に始める。ファイルが無い・読めないときは、待っている間の確認でエラーにする。
			artResources_.clear();
			for (uint32_t i = 0; i < ART_COUNT; ++i) {
				switch (ART_TABLE[i].kind) {
				case ArtKind::Mesh:
					artResources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::MeshResource>(ART_TABLE[i].path));
					break;
				case ArtKind::Texture:
					artResources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::GPUResource>(ART_TABLE[i].path));
					break;
				case ArtKind::Particle:
					artResources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::ParticleSystemData>(ART_TABLE[i].path));
					break;
				}
			}

			// fx と絵のアセットが全部読み終わるまで待ってから CreateWorld する(絵は表に必ず 1 つ以上あるので、毎回待つ)
			dungeon_        = dungeon;
			enemyTable_     = enemyTable;
			growth_         = growth;
			magicTable_     = magicTable;
			attributeTable_ = attributeTable;
			waitingFx_      = true;
		}


		/************************************/




		/**
		 * インゲーム
		 */
		void InGameState::OnEnter(DungeonFlow& flow)
		{
			flow.SetGameplayPaused(false);
			notificationCount_ = 0;
			elapsed_           = 0.0f;
			menuOpen_          = false;
			menuFocus_         = MAGIC_MENU_FOCUS_SLOTS;
			menuSlotCursor_    = 0;
			menuOwnedCursor_   = 0;
			menuRepeatX_.Reset();
			menuRepeatY_.Reset();
			quitConfirm_.Reset();
		}


		void InGameState::OnExit(DungeonFlow& /*flow*/)
		{
			// クリア / ゲームオーバー / タイトルへ戻るときに、トリガーを硬いまま残さない(10 §2.4)。
			auto& input = GameInput::Get();
			input.SetTriggerResistance(aq::hid::PadAxis::LTrigger, 0.0f, 0.0f);
			input.SetTriggerResistance(aq::hid::PadAxis::RTrigger, 0.0f, 0.0f);
		}


		void InGameState::UpdateNotifications(const ecs::DungeonSessionComponent& session, const float dt)
		{
			// 1. 時間切れの行を除く(古い順を保って詰める)。
			int32_t kept = 0;
			for (int32_t i = 0; i < notificationCount_; ++i) {
				const float remaining = notificationRemaining_[i] - dt;
				if (remaining <= 0.0f) { continue; }
				if (kept != i) { notifications_[kept] = std::move(notifications_[i]); }
				notificationRemaining_[kept] = remaining;
				++kept;
			}
			notificationCount_ = static_cast<uint8_t>(kept);

			// 2. 未読の通知を取り出して下に足す。行が埋まっていたら一番古い行を押し出す。
			//    読む側の位置を進めるのはメインスレッドのここだけ(02 §7)。
			auto* notification = aq::ecs::EntityContext::Get().GetComponent<ecs::NotificationComponent>(session.playerHandle);
			if (notification == nullptr) { return; }

			while (const char* text = notification->Front()) {
				if (notificationCount_ >= HUD_NOTIFICATION_COUNT) {
					for (int32_t i = 1; i < notificationCount_; ++i) {
						notifications_[i - 1]         = std::move(notifications_[i]);
						notificationRemaining_[i - 1] = notificationRemaining_[i];
					}
					--notificationCount_;
				}
				notifications_[notificationCount_]         = text;
				notificationRemaining_[notificationCount_] = NOTIFICATION_LIFETIME;
				++notificationCount_;
				notification->Pop();
			}
		}


		bool InGameState::UpdateQuitConfirm(DungeonFlow& flow, const bool resultDecided)
		{
			// 魔法メニューを開いている間は確認を開かない(Menu は魔法メニューの「戻る / 閉じる」に効く。11 §5)。
			if (menuOpen_) { return false; }

			// 結果が出た後(クリア / ゲームオーバーへの遷移中)は開かない。
			return quitConfirm_.Update(!resultDecided, &flow);
		}


		void InGameState::UpdateMagicMenu(DungeonFlow& flow, const ecs::DungeonSessionComponent& session, const float dt)
		{
			auto& input   = GameInput::Get();
			auto& screens = aq::ui::UIContext::Get().Screens();
			auto* holder  = aq::ecs::EntityContext::Get().GetComponent<ecs::MagicInventoryComponent>(session.playerHandle);
			if (holder == nullptr || !session.magicTable) { return; }
			rules::MagicInventory& inventory = holder->inventory;

			// カーソル移動。押している向きを長押し(aq::ui::UIRepeat。エンジン)に渡す: 押した瞬間に 1 回、押し続けると繰り返す。
			// 繰り返しは端で止め、押し直したときだけ端から反対の端へ回り込む(11 §12.3)。
			// 上下は W/S・十字キー + 左スティック、左右は A/D・十字キー + 左スティック。
			const aq::math::Vector2 stickValue = input.GetStick(GameAction::Move);
			bool repeatY = false;
			bool repeatX = false;
			// 上(MoveForward / スティック上 = +Y)は -1、下は +1(行の並びの向き)。
			const int32_t move  = menuRepeatY_.Update(aq::ui::UIRepeat::DirectionOf(input.IsPressed(GameAction::MoveForward), input.IsPressed(GameAction::MoveBackward), -stickValue.y, STICK_EDGE), dt, repeatY);
			const int32_t moveX = menuRepeatX_.Update(aq::ui::UIRepeat::DirectionOf(input.IsPressed(GameAction::MoveLeft),    input.IsPressed(GameAction::MoveRight),    stickValue.x, STICK_EDGE), dt, repeatX);

			if (!menuOpen_) {
				// 閉じている: MagicMenu で開く(1 回の押下で開くだけ。Menu はゲーム終了の確認を開く。11 §5)。
				if (!input.IsTriggered(GameAction::MagicMenu)) { return; }

				menuOpen_        = true;
				menuFocus_       = MAGIC_MENU_FOCUS_SLOTS;
				menuSlotCursor_  = static_cast<uint8_t>(inventory.selectedSlot);
				menuOwnedCursor_ = 0;
				flow.SetGameplayPaused(true);
				screens.Push(SCREEN_MAGIC_MENU);
				aq::StartupMark("[md] menu: open");
				return;
			}

			// 開いている。Top が魔法メニューになる(Push の反映)まで操作しない。
			auto* menu = dynamic_cast<MagicMenuScreen*>(screens.Top());
			if (menu == nullptr) { return; }

			// 「戻る / 閉じる」は MagicMenu(Tab / Y)と Menu(Esc / Start)のどちらでも効く(11 §5)。
			const bool back = input.IsTriggered(GameAction::MagicMenu) || input.IsTriggered(GameAction::Menu);

			if (menuFocus_ == MAGIC_MENU_FOCUS_SLOTS) {
				const bool    byX  = (moveX != 0);   // スロットは横並びだが、W/S でも動かす
				const int32_t step = byX ? moveX : move;
				if (step != 0) {
					const int32_t next = static_cast<int32_t>(menuSlotCursor_) + step;
					// 長押しの繰り返しは端で止める。押し直しだけ回り込む。
					if (!((byX ? repeatX : repeatY) && (next < 0 || next >= HUD_SLOT_COUNT))) {
						menuSlotCursor_ = static_cast<uint8_t>((next + HUD_SLOT_COUNT) % HUD_SLOT_COUNT);
					}
				}
				if (input.IsTriggered(GameAction::Confirm) && inventory.ownedCount > 0) {
					// そのスロットの魔法がある位置から始める(無ければ先頭)。
					const int32_t current = (inventory.slots[menuSlotCursor_] >= 0)
					                  ? rules::FindOwned(inventory, inventory.slots[menuSlotCursor_]) : -1;
					menuOwnedCursor_ = static_cast<uint8_t>((current >= 0) ? current : 0);
					menuFocus_       = MAGIC_MENU_FOCUS_OWNED;
				} else if (input.IsTriggered(GameAction::Attack)) {
					if (rules::ClearSlot(inventory, menuSlotCursor_)) {
						aq::StartupMarkf("[md] menu: clear slot=%d", static_cast<int32_t>(menuSlotCursor_) + 1);
					}
				} else if (back) {
					menuOpen_ = false;
					flow.SetGameplayPaused(false);
					screens.Pop();
					aq::StartupMark("[md] menu: close");
					return;
				}
			} else {
				const int32_t count = inventory.ownedCount;
				if (moveX != 0 && count > 0) {
					// 左右: 1 マス(端は、押し直しなら回り込み、長押しの繰り返しなら止まる)
					const int32_t next = static_cast<int32_t>(menuOwnedCursor_) + moveX;
					if (!(repeatX && (next < 0 || next >= count))) {
						menuOwnedCursor_ = static_cast<uint8_t>((next + count) % count);
					}
				} else if (move != 0 && count > 0) {
					// 上下: 1 行(列数だけ動く。行の先が無ければ動かない)
					const int32_t target = static_cast<int32_t>(menuOwnedCursor_) + move * MAGIC_MENU_OWNED_COLS;
					if (target >= 0 && target < count) { menuOwnedCursor_ = static_cast<uint8_t>(target); }
				}
				if (input.IsTriggered(GameAction::Confirm) && count > 0) {
					const int32_t magicIndex = inventory.owned[menuOwnedCursor_];
					rules::AssignSlot(inventory, menuSlotCursor_, magicIndex);
					aq::StartupMarkf("[md] menu: assign slot=%d magic=%s slots=%d,%d,%d", static_cast<int32_t>(menuSlotCursor_) + 1,
					                 session.magicTable->magics[static_cast<uint32_t>(magicIndex)].id.c_str(),
					                 inventory.slots[0], inventory.slots[1], inventory.slots[2]);
					menuFocus_ = MAGIC_MENU_FOCUS_SLOTS;
				} else if (back) {
					menuFocus_ = MAGIC_MENU_FOCUS_SLOTS;
				}
			}

			MagicMenuView view;
			BuildMagicMenuView(inventory, session, menuFocus_, menuSlotCursor_, menuOwnedCursor_, view);
			menu->SetView(view);
		}


		void InGameState::OnUpdate(DungeonFlow& flow, const float dt)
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
			// 通知は HUD が出ていなくても取り出し、時間も進める(リングに溜めたままにしない)。
			if (session != nullptr) {
				UpdateNotifications(*session, dt);

				// ゲーム終了の確認を先に処理し、扱ったフレームは魔法メニューの入力を読まない(1 回の押下で 1 段だけ。11 §6.1)。
				const bool resultDecided = (result != nullptr && result->result != ecs::DungeonResult::None);
				if (!UpdateQuitConfirm(flow, resultDecided)) {
					UpdateMagicMenu(flow, *session, dt);
				}

				// 魔法メニューか終了の確認を開いている間は、経過時間・波ゲージの時間を進めない(11 §4.3・§6.3)。
				const bool paused = menuOpen_ || quitConfirm_.IsOpen();
				if (!paused) { elapsed_ += dt; }
				if (auto* hud = dynamic_cast<HudScreen*>(screens.Top())) {
					// 開いたフレームは Push の反映待ちで Top がまだ HUD なので、ここで止める(11 §4.3)。
					UpdateHud(*hud, *session, paused, paused ? 0.0f : dt);
					hud->SetNotifications(notifications_, notificationCount_);
				}
			}

			if (result == nullptr) { return; }

			switch (result->result) {
			case ecs::DungeonResult::Cleared:
				// 自動確認用。書式は固定(05)。
				aq::StartupMark("[md] result: Cleared");
				{
					ClearStats stats;
					stats.seconds = elapsed_;
					stats.kills   = result->killCount;
					if (session != nullptr) {
						if (const auto* playerStats = context.GetComponent<ecs::PlayerStatsComponent>(session->playerHandle)) {
							stats.level = playerStats->level;
						}
						if (const auto* magic = context.GetComponent<ecs::MagicInventoryComponent>(session->playerHandle)) {
							stats.magics = magic->inventory.ownedCount;
						}
					}
					aq::StartupMarkf("[md] clear stats: time=%.1f kills=%d level=%d magics=%d", stats.seconds,
					                 static_cast<int32_t>(stats.kills), static_cast<int32_t>(stats.level), static_cast<int32_t>(stats.magics));
					screens.Replace(SCREEN_CLEAR);
					flow.ChangeState(std::make_unique<ClearState>(stats));
				}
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
		void ClearState::OnUpdate(DungeonFlow& flow, const float dt)
		{
			// 画面の Replace が反映されるまで Top は別の画面なので、ClearScreen になったときに 1 回だけ渡す。
			if (!statsShown_) {
				if (auto* screen = dynamic_cast<ClearScreen*>(aq::ui::UIContext::Get().Screens().Top())) {
					screen->SetStats(stats_);
					statsShown_ = true;
				}
			}
			ResultMenuState::OnUpdate(flow, dt);
		}


		void ResultMenuState::OnEnter(DungeonFlow& flow)
		{
			// System は結果欄を見て止まっているが、一時停止も立てておく(02 §2)。
			flow.SetGameplayPaused(true);

			// 画面側も OnEnter で先頭の項目を選んだ見た目にする。
			cursor_     = 0;
			repeatY_.Reset();
		}


		void ResultMenuState::OnUpdate(DungeonFlow& flow, const float dt)
		{
			auto& input = GameInput::Get();

			// カーソル移動: W/S・D-Pad 上下 + 左スティック上下の押しっぱなしを長押し(UIRepeat)に渡す。
			// 繰り返しは端で止め、押し直したときだけ回り込む(11 §12.3)。
			bool repeated = false;
			const int32_t move = repeatY_.Update(aq::ui::UIRepeat::DirectionOf(
				input.IsPressed(GameAction::MoveForward), input.IsPressed(GameAction::MoveBackward),
				-input.GetStick(GameAction::Move).y, STICK_EDGE), dt, repeated);

			auto& screens = aq::ui::UIContext::Get().Screens();

			const int32_t nextCursor = static_cast<int32_t>(cursor_) + move;
			if (move != 0 && !(repeated && (nextCursor < 0 || nextCursor >= RESULT_MENU_COUNT))) {
				cursor_ = static_cast<uint8_t>((nextCursor + RESULT_MENU_COUNT) % RESULT_MENU_COUNT);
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
