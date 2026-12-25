#include "stdafx.h"
#include "DungeonStates.h"
#include "UI/Font/FontAssetCache.h"
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/GrowthTable.h"
#include "Data/MagicTable.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonCameraSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/TorchLightSystem.h"
#include "ECS/Interaction.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Magic.h"
#include "Rules/Growth.h"
#include "UI/MagicDungeonScreens.h"
#include "Core/AppHost.h"
#include "Sound/SoundClip.h"
#include "Sound/SoundEngine.h"
#include "Rendering/Pipeline/Passes/ShadowPass.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

			/**
			 * 唱えている間と放った後の見せ方(14 §5.1)。CAST は唱えている間、RELEASE は放った後。時間は [秒]。
			 * SCENE_DARK は極大魔法で暗くした部屋の明るさ(平行光・環境光・松明の倍率)
			 */
			static constexpr float CAST_SCENE_DARK     = 0.30f;
			static constexpr float CAST_GROW_RATE      = 0.70f;   // 唱える長さのうち、光が育ちきるまでの割合
			static constexpr float CAST_SHUT_TIME      = 0.12f;   // 放つ直前に光が縮む時間
			static constexpr float CAST_LIGHT_MID      = 1.4f;
			static constexpr float CAST_LIGHT_GRAND    = 2.4f;
			static constexpr float RELEASE_VIEW_TIME   = 1.60f;
			static constexpr float RELEASE_DARK_HOLD   = 0.45f;
			static constexpr float RELEASE_LIGHT_MID   = 5.0f;
			static constexpr float RELEASE_LIGHT_GRAND = 9.0f;
			static constexpr float RELEASE_WIDEN_DEG   = 6.0f;
			static constexpr float BLAST_VIEW_TIME     = 0.90f;
			static constexpr float MAGIC_LIGHT_RANGE   = 14.0f;

			/** 氷の極大魔法: 砕けるまで(GenerateMagicLevels.py の zero_area の until)と、霜が引き終わるまで。凍っている間の青い光の強さ */
			static constexpr float FREEZE_TIME         = 1.85f;
			static constexpr float FREEZE_VIEW_TIME    = 2.70f;
			static constexpr float FREEZE_LIGHT        = 2.6f;

			/** 炎・雷の極大魔法: 見せ方が終わるまで、燃えている間・嵐の間の光の強さ */
			static constexpr float STORM_VIEW_TIME     = 2.20f;
			static constexpr float BURN_LIGHT          = 5.0f;
			static constexpr float STORM_LIGHT         = 2.0f;
			static constexpr float STORM_FLASH_LIGHT   = 11.0f;

			/** 雷の極大魔法で強く光る時刻 [秒] と強さ。最後は keraunos_end の at(GenerateMagicLevels.py)に合わせる */
			struct StormFlash
			{
				float time;
				float power;
			};
			static constexpr StormFlash STORM_FLASHES[] = { { 0.0f, 0.75f }, { 0.45f, 0.45f }, { 0.92f, 1.0f } };

			/** 闇の極大魔法: 飲み込んでから弾けるまで(GenerateMagicLevels.py の ENGULF)と、唱えている間・飲み込む間の部屋の明るさ */
			static constexpr float ENGULF_TIME         = 0.82f;
			static constexpr float NIGHT_SCENE_DARK    = 0.12f;
			static constexpr float NIGHT_ENGULF_DARK   = 0.03f;


namespace app
{
	namespace md
	{
		namespace
		{
			/** 読む前にロード画面を見せるフレーム数(同期で読む間は画面が止まるので、先に 1 枚描かせる) */
			static constexpr int32_t LOADING_WAIT_FRAME_COUNT = 5;

			/** どのダンジョンを読むか(03 §1) */
			static const char* DUNGEON_LIST_PATH = "Assets/MagicDungeon/Dungeons/DungeonList.json";

			/** タイトルの背景の 3D の場面のマップ(11 §16.4.1) */
			static const char* TITLE_DUNGEON_PATH = "Assets/MagicDungeon/Dungeons/Title.dungeon.json";

			/** タイトルのカメラ(11 §16.5) */
			static constexpr float TITLE_CAMERA_DISTANCE_START = 4.2f;   // 魔女の後ろへの距離 [m](t = 0)
			static constexpr float TITLE_CAMERA_DISTANCE_END   = 3.4f;   // 寄りきった距離 [m]
			static constexpr float TITLE_CAMERA_APPROACH_TIME  = 20.0f;  // 寄りきるまでの秒数(減速しながら寄る)
			static constexpr float TITLE_CAMERA_SWING_DEG      = 3.0f;   // 左右に振る角度 [度]
			static constexpr float TITLE_CAMERA_SWING_PERIOD   = 14.0f;  // 振る周期 [秒]
			static constexpr float TITLE_CAMERA_HEIGHT         = 1.5f;   // 魔女の足元からの高さ [m]
			static constexpr float TITLE_CAMERA_LOOK_AHEAD     = 6.0f;   // 注視点の前への距離 [m]
			static constexpr float TITLE_CAMERA_TARGET_HEIGHT  = 1.2f;   // 注視点の足元からの高さ [m]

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
			static constexpr float STAIRS_PROMPT_HEIGHT = 1.7f;

			/** スティック上下をカーソル移動として拾うしきい値 */
			static constexpr float STICK_EDGE = 0.5f;

			/** 通知欄の 1 行が消えるまでの時間 [秒](04 §2) */
			static constexpr float NOTIFICATION_LIFETIME = 4.0f;

			/** 詠唱の音を消す長さ [秒](14 §5.4): 放ったとき / やめた・結果が出たとき */
			static constexpr float CHARGE_FADE_RELEASE = 0.03f;
			static constexpr float CHARGE_FADE_CANCEL  = 0.10f;


			/** 魔法の音を鳴らす。先に読んであるので、ここの Load は同じものを返すだけ。file が空なら何もしない */
			aq::sound::SoundHandle PlayMagicSound(const std::string& file, const char* kind, const std::string& magicId)
			{
				aq::sound::SoundHandle handle;
				if (file.empty() || !aq::sound::SoundEngine::IsAvailable()) { return handle; }

				const auto clip = aq::res::ResourceManager::Get().Load<aq::sound::SoundClip>(file.c_str());
				if (clip && clip->IsCompleted()) { handle = aq::sound::SoundEngine::Get().Play(clip, aq::sound::SoundBusId::SE); }

				// 自動確認用。書式は固定(14 §5.4)。
				aq::StartupMarkf("[md] sound: play kind=%s magic=%s ok=%d", kind, magicId.c_str(), handle.IsValid() ? 1 : 0);
				return handle;
			}

			/** 見出しのフォント(MagicDungeonHeading.textstyle.json の fontPath と同じ) */
			static constexpr const char* HEADING_FONT_PATH = "Assets/Font/ZenAntique/atlas.json";

			/** 主人公のモデルが描けるようになるのを待つ上限 [秒](読めなくても、黒いままにしない) */
			static constexpr float MODEL_WAIT_SECONDS = 3.0f;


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


			/** 放った後の見せ方が続く時間 [秒] */
			float CalcReleaseViewTime(const MagicDef& def)
			{
				if (def.level < MAGIC_LEVEL_COUNT) { return RELEASE_VIEW_TIME; }
				if (def.attribute == "Ice") { return FREEZE_VIEW_TIME; }
				return (def.attribute == "Fire" || def.attribute == "Thunder") ? STORM_VIEW_TIME : RELEASE_VIEW_TIME;
			}


			/** 闇の極大魔法か */
			bool IsDarkGrand(const MagicDef& def)
			{
				return def.level >= MAGIC_LEVEL_COUNT && def.attribute == "Dark";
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
					slot.iconIndex = GetMagicCell(def);
					slot.color    = ecs::GetAttributeColor(attributeTable, attribute);
					slot.cooldown = (ownedIndex >= 0) ? inventory.cooldown[ownedIndex] : 0.0f;
					slot.cooldownRate = (def.cooldown > 0.0f) ? std::clamp(slot.cooldown / static_cast<float>(def.cooldown), 0.0f, 1.0f) : 0.0f;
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
					if (magicIndex < 0 || magicIndex >= count) { continue; }
					view.slotIcons[i]  = GetMagicCell(table.magics[static_cast<uint32_t>(magicIndex)]);
					view.slotColors[i] = MagicColor(session, magicIndex);
				}

				view.ownedCount = static_cast<uint8_t>(inventory.ownedCount);
				static_assert(MAGIC_MENU_OWNED_COUNT == MAGIC_CELL_COUNT && MAGIC_MENU_OWNED_COLS == MAGIC_ATTRIBUTE_COUNT, "所持魔法欄のマスは属性 × 段階");
				for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
					// マスの番号はアイコンの番号と同じ(14 §3.4)。持っていないマスは、アイコンを出さない。
					const int32_t magicIndex = table.FindByCell(i);
					if (magicIndex < 0 || rules::FindOwned(inventory, magicIndex) < 0) { continue; }
					view.ownedIcons[i]  = i;
					view.ownedColors[i] = MagicColor(session, magicIndex);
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
				} else {
					cursorMagic = table.FindByCell(ownedCursor);
					if (cursorMagic >= 0 && rules::FindOwned(inventory, cursorMagic) < 0) {
						view.detailName = "まだ持っていない";
						return;
					}
				}
				if (cursorMagic < 0 || cursorMagic >= count) {
					view.detailName = "空きスロット";
					return;
				}
				const MagicDef& def = table.magics[static_cast<uint32_t>(cursorMagic)];
				char cooldown[32];
				char castTime[32];
				std::snprintf(cooldown, sizeof(cooldown), "%.1f 秒", def.cooldown);
				std::snprintf(castTime, sizeof(castTime), "%.1f 秒", def.castTime);
				view.detailName      = def.name;
				view.detailIcon      = GetMagicCell(def);
				view.detailValues[0] = AttributeLabel(def.attribute);
				view.detailValues[1] = (def.level >= MAGIC_LEVEL_COUNT) ? "極大魔法" : std::to_string(def.level);
				view.detailValues[2] = std::to_string(static_cast<int32_t>(std::lround(def.mpCost)));
				view.detailValues[3] = std::to_string(static_cast<int32_t>(std::lround(def.power)));
				view.detailValues[4] = (def.castTime > 0.0f) ? castTime : "すぐ";
				view.detailValues[5] = cooldown;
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
						promptAction = GameAction::Interact;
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
							item.age   = ecs::FLOATING_TEXT_LIFETIME - text->remaining;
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

			mapLoaded_ = false;
			ready_     = false;
			has3D_     = false;
			worldCreated_ = false;
			modelWait_    = 0.0f;
			starting_  = false;
			cameraTime_ = 0.0f;
			mapError_.clear();
			dungeon_.reset();
			intro_ = TitleIntro();
			SetScreenCover(0.0f);

			// 背景の 3D の場面: マップを読み、読めたら絵のアセットの読み込みを始める(11 §16.4.4)
			auto dungeon = std::make_shared<DungeonData>();
			if (LoadDungeonData(TITLE_DUNGEON_PATH, *dungeon, mapError_)) {
				dungeon_   = dungeon;
				mapLoaded_ = true;

				// 魔女の足元(S のマスの中心)と前向き(S から G の XZ の単位ベクトル。CreateTitleWorld と同じ式)
				witchFoot_ = aq::math::Vector3(dungeon_->TileCenterX(dungeon_->startX), 0.0f, dungeon_->TileCenterZ(dungeon_->startY));
				const float dirX   = dungeon_->TileCenterX(dungeon_->stairsX) - witchFoot_.x;
				const float dirZ   = dungeon_->TileCenterZ(dungeon_->stairsY) - witchFoot_.z;
				const float length = std::sqrt(dirX * dirX + dirZ * dirZ);
				witchForward_ = (length > 0.0f) ? aq::math::Vector3(dirX / length, 0.0f, dirZ / length) : aq::math::Vector3(0.0f, 0.0f, 1.0f);

				artLoader_.Start();
			} else if (mapError_.empty()) {
				mapError_ = "読み込めません";
			}
		}


		void TitleState::OnUpdate(DungeonFlow& flow, const float dt)
		{
			auto* title = dynamic_cast<TitleScreen*>(aq::ui::UIContext::Get().Screens().Top());

			// 1. 読み込みと画面の準備(終了確認より前。終了確認を扱ったフレームでも進める。11 §16.4.4)
			if (!ready_) {
				if (!mapLoaded_) {
					aq::StartupMarkf("[md] title: no 3d (map: %s)", mapError_.c_str());
					ready_ = true;
				} else if (artLoader_.HasError()) {
					const char* failedPath = artLoader_.GetFailedPath();
					aq::StartupMarkf("[md] title: no 3d (art: %s)", (failedPath != nullptr) ? failedPath : "");
					artLoader_.Clear();
					ready_ = true;
				} else if (worldCreated_) {
					// 魔女のモデルが描けるようになってから明ける(明けた後に突然現れないように)
					modelWait_ += dt;
					ready_ = flow.IsPlayerModelReady() || modelWait_ >= MODEL_WAIT_SECONDS;
				} else if (artLoader_.IsDone()) {
					has3D_        = flow.CreateTitleWorld(dungeon_, artLoader_.Take());
					worldCreated_ = has3D_;
					if (!has3D_) {
						aq::StartupMark("[md] title: no 3d (world)");
						ready_ = true;
					}
				}
				if (ready_) {
					aq::StartupMarkf("[md] title: ready has3d=%d", has3D_ ? 1 : 0);
					if (has3D_) { intro_.Preload(); }

					// 見出しのフォント(ロード画面・魔法メニュー・結果の画面)を、使う前に読んでおく。
					// 起動直後に読むと、ロゴや場面の読み込みを待たせる。
					aq::ui::FontAssetCache::Get().Load(HEADING_FONT_PATH);
				}
			}

			// 画面への呼び出しは Top がタイトルのフレームに毎回行う(Replace の反映待ち・終了確認の間は Top が別の画面。
			// SetReady / BeginStart は 2 回目以降何もしない)
			if (ready_ && title != nullptr) {
				title->SetReady(has3D_);
				if (starting_) {
					if (intro_.IsStarted()) { title->BeginIntro(); }
					else                    { title->BeginStart(); }
				}
			}

			// 3D の開始の演出中は、カメラも影の中心も演出が決める(13)
			if (intro_.IsStarted()) {
				UpdateIntro(flow, title, dt);
				return;
			}

			if (has3D_) {
				WriteCamera(CalcIdleCamera(cameraTime_));
				FollowShadowCenter(witchFoot_);
				if (ready_) { cameraTime_ += dt; }   // ready のフレームを t = 0 にする
			}

			// 2. 開始の演出中は、終わったらローディングへ。終了確認も入力も扱わない
			if (starting_) {
				if (title != nullptr && title->IsStartFinished()) {
					aq::ui::UIContext::Get().Screens().Replace(SCREEN_LOADING);
					flow.ChangeState(std::make_unique<LoadingState>());
				}
				return;
			}

			// 3. ゲーム終了の確認を扱ったフレームは、決定入力でゲームを始めない(「いいえ」を決めた Confirm など。11 §6.1)。
			if (quitConfirm_.Update(true, nullptr)) { return; }

			// 4. 決定入力(Top がタイトルのときだけ受ける)
			if (title == nullptr) { return; }
			if (!GameInput::Get().IsTriggered(GameAction::Confirm)) { return; }

			if (ready_) {
				starting_ = true;
				aq::StartupMark("[md] title: start");
				const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const ecs::DungeonSessionComponent>();
				if (has3D_ && session != nullptr) {
					intro_.Start(flow, session->playerHandle, witchFoot_, witchForward_, CalcIdleCamera(cameraTime_));
					title->BeginIntro();
				} else {
					title->BeginStart();
				}
			} else {
				// まだ黒い間は、演出を省いてすぐローディングへ
				aq::ui::UIContext::Get().Screens().Replace(SCREEN_LOADING);
				flow.ChangeState(std::make_unique<LoadingState>());
			}
		}


		void TitleState::UpdateIntro(DungeonFlow& flow, TitleScreen* title, const float dt)
		{
			if (GameInput::Get().IsTriggered(GameAction::Confirm)) { intro_.Skip(); }

			intro_.Update(flow, dt);
			WriteCamera(intro_.GetCamera());
			FollowShadowCenter(intro_.GetFoot());
			if (title != nullptr) { title->SetWhite(intro_.GetWhite()); }
			if (!intro_.IsFinished()) { return; }

			// 地を白にするのは、画面を替える前(替えたフレームから白で描かれる。13 §4)
			SetScreenCover(1.0f);
			aq::ui::UIContext::Get().Screens().Replace(SCREEN_LOADING);
			flow.ChangeState(std::make_unique<LoadingState>());
		}


		TitleCamera TitleState::CalcIdleCamera(const float t)
		{
			TitleCamera placement;
			placement.height       = TITLE_CAMERA_HEIGHT;
			placement.targetHeight = TITLE_CAMERA_TARGET_HEIGHT;

			// 距離: 4.2 m から 3.4 m へ、減速しながら寄り(1 − (1 − u)^2)、寄りきったら止まる
			const float u        = std::clamp(t / TITLE_CAMERA_APPROACH_TIME, 0.0f, 1.0f);
			const float approach = 1.0f - (1.0f - u) * (1.0f - u);
			placement.distance = TITLE_CAMERA_DISTANCE_START + (TITLE_CAMERA_DISTANCE_END - TITLE_CAMERA_DISTANCE_START) * approach;

			// 前向きを Y 軸回りに ±3 度、ゆっくり振る
			constexpr float TWO_PI = 6.28318531f;
			placement.swing = TITLE_CAMERA_SWING_DEG * (TWO_PI / 360.0f) * std::sin(TWO_PI * t / TITLE_CAMERA_SWING_PERIOD);
			return placement;
		}


		void TitleState::WriteCamera(const TitleCamera& placement)
		{
			aq::Camera* const camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
			if (camera == nullptr) { return; }

			const float c = std::cos(placement.swing);
			const float s = std::sin(placement.swing);
			const float forwardX = witchForward_.x * c + witchForward_.z * s;
			const float forwardZ = -witchForward_.x * s + witchForward_.z * c;
			// 基準の足元。右は、前向き (x, z) に対して (z, -x)
			const float baseX    = witchFoot_.x + witchForward_.x * placement.travel + witchForward_.z * placement.side;
			const float baseZ    = witchFoot_.z + witchForward_.z * placement.travel - witchForward_.x * placement.side;

			// 位置 = 基準 + 後ろ向き × 距離 + 上 × 高さ。注視点 = 基準 + 前向き × 先 + 上 × 高さ(11 §16.5)
			const aq::math::Vector3 eye(baseX - forwardX * placement.distance,
			                            witchFoot_.y + placement.height,
			                            baseZ - forwardZ * placement.distance);
			const aq::math::Vector3 target(baseX + forwardX * TITLE_CAMERA_LOOK_AHEAD,
			                               witchFoot_.y + placement.targetHeight,
			                               baseZ + forwardZ * TITLE_CAMERA_LOOK_AHEAD);

			camera->SetPosition(eye);
			camera->SetTarget(target);
			ecs::DungeonCameraSystem::WidenMainCamera(placement.widenDeg);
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
			extraStarted_ = false;
			extraResources_.clear();
			dungeon_.reset();
			enemyTable_.reset();
			growth_.reset();
			magicTable_.reset();
			attributeTable_.reset();
			fxResources_.clear();
			fxFiles_.clear();
			artLoader_.Clear();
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

				// エフェクトが使う画像と板、音。先に読めていなくても遊べるので、失敗は待たずに進む(粒と音のほうでログに出る)
				if (allCompleted && !extraStarted_) {
					StartExtraResources();
					extraStarted_ = true;
				}
				for (const auto& resource : extraResources_) {
					if (!resource->IsCompleted() && !resource->IsFailed()) { allCompleted = false; }
				}

				// 絵のアセット(床・壁・天井の OBJ・PNG。09 §11.2)。fx と同じく、1 つでも失敗したらエラーでタイトルへ戻す
				if (artLoader_.HasError()) {
					aq::StartupMarkf("[md] dungeon load error: %s: art: 読み込めません", artLoader_.GetFailedPath());
					waitingFx_ = false;
					artLoader_.Clear();
					screens.Replace(SCREEN_TITLE);
					flow.ChangeState(std::make_unique<TitleState>());
					return;
				}
				if (!artLoader_.IsDone()) { allCompleted = false; }
				if (!allCompleted) { return; }

				waitingFx_ = false;
				auto artResources = artLoader_.Take();
				aq::StartupMarkf("[md] art: loaded=%d", static_cast<int32_t>(artResources.size()));
				// 読んだものは、絵のアセットと一緒にワールドを壊すまで持つ
				artResources.insert(artResources.end(), extraResources_.begin(), extraResources_.end());
				flow.CreateWorld(dungeon_, enemyTable_, growth_, magicTable_, attributeTable_, fxResources_, artResources);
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
				for (const FxDef* fx : { &magic.fx.cast, &magic.fx.body, &magic.fx.hit, &magic.fx.area, &magic.fx.charge, &magic.fx.target, &magic.fx.scatter.fx }) { preloadFx(*fx); }
			}
			// 敵(被弾・ガード・撃破・予備動作・攻撃。08 §4)と主人公の物理攻撃(振り)
			for (const EnemyDef& enemy : enemyTable->enemies) {
				for (const FxDef* fx : { &enemy.fx.hit, &enemy.fx.guard, &enemy.fx.defeat }) { preloadFx(*fx); }
				for (const EnemyAttackDef& attack : enemy.attacks) {
					preloadFx(attack.fxWindup);
					preloadFx(attack.fxAttack);
				}
			}
			preloadFx(growth->melee.fx.swing);
			for (const char* file : { ecs::CHEST_GLOW_LEVEL2_PATH, ecs::CHEST_GLOW_LEVEL3_PATH }) { preloadFx({ file, 0.0f }); }   // 宝箱の光(14 §4)
			preloadFx(growth->dodge.fx.step);
			preloadFx(growth->dodge.fx.just);
			// 絵のアセット(床・壁・天井・松明・がれき・宝箱・扉・階段。09 §11.2・§11.9)の読み込みも同時に始める。ファイルが無い・読めないときは、待っている間の確認でエラーにする。
			artLoader_.Start();

			// fx と絵のアセットが全部読み終わるまで待ってから CreateWorld する(絵は表に必ず 1 つ以上あるので、毎回待つ)
			dungeon_        = dungeon;
			enemyTable_     = enemyTable;
			growth_         = growth;
			magicTable_     = magicTable;
			attributeTable_ = attributeTable;
			waitingFx_      = true;
		}


		void LoadingState::StartExtraResources()
		{
			auto& manager = aq::res::ResourceManager::Get();
			for (const auto& fx : fxResources_) {
				for (const aq::particle::EmitterData& emitter : fx->GetEmitters()) {
					if (!emitter.renderer.texture.empty()) { extraResources_.push_back(manager.Load<aq::res::GPUResource>(emitter.renderer.texture.c_str())); }
					if (!emitter.renderer.mesh.empty())    { extraResources_.push_back(manager.Load<aq::res::MeshResource>(emitter.renderer.mesh.c_str())); }
				}
			}
			for (const MagicDef& magic : magicTable_->magics) {
				if (magic.mark.IsSet()) { extraResources_.push_back(manager.Load<aq::res::GPUResource>(magic.mark.texture.c_str())); }   // 壁の痕(07 §11)
			}
			for (const MagicDef& magic : magicTable_->magics) {
				for (const std::string* file : { &magic.sound.charge, &magic.sound.cast, &magic.sound.hit }) {
					if (!file->empty()) { extraResources_.push_back(manager.Load<aq::sound::SoundClip>(file->c_str())); }   // 魔法の音(14 §5.4)
				}
			}
			if (!growth_->dodge.justSound.empty()) { extraResources_.push_back(manager.Load<aq::sound::SoundClip>(growth_->dodge.justSound.c_str())); }
			extraResources_.erase(std::remove(extraResources_.begin(), extraResources_.end(), nullptr), extraResources_.end());
			aq::StartupMarkf("[md] fx: extra=%d", static_cast<int32_t>(extraResources_.size()));
		}


		/************************************/




		/**
		 * インゲーム
		 */
		void InGameState::OnEnter(DungeonFlow& flow)
		{
			flow.SetGameplayPaused(false);
			noticeCount_       = 0;
			castDenied_        = false;
			mpRestored_        = false;
			acquiredMagic_     = -1;
			acquiredSlot_      = -1;
			modelWait_         = 0.0f;
			elapsed_           = 0.0f;
			menuOpen_          = false;
			menuClosing_       = false;
			menuFocus_         = MAGIC_MENU_FOCUS_SLOTS;
			menuSlotCursor_    = 0;
			menuOwnedCursor_   = 0;
			menuRepeatX_.Reset();
			menuRepeatY_.Reset();
			quitConfirm_.Reset();
			chargeMagic_       = -1;
			chargeSound_       = {};
			soundPaused_       = false;
			if (auto* sound = aq::ecs::EntityContext::Get().GetSingletonComponent<ecs::MagicSoundComponent>()) { sound->Clear(); }
			ResetCastView();
		}


		void InGameState::OnExit(DungeonFlow& /*flow*/)
		{
			ResetCastView();

			// 倒されたフレームは、まだ唱えている状態のままここへ来る。詠唱の音を残さない(14 §5.4)。
			const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const ecs::DungeonSessionComponent>();
			StopChargeSound((session != nullptr) ? session->magicTable.get() : nullptr, "Result", CHARGE_FADE_CANCEL);
			if (soundPaused_ && aq::sound::SoundEngine::IsAvailable()) { aq::sound::SoundEngine::Get().ResumeBus(aq::sound::SoundBusId::SE); }
			soundPaused_ = false;

			// クリア / ゲームオーバー / タイトルへ戻るときに、トリガーを硬いまま残さない(10 §2.4)。
			auto& input = GameInput::Get();
			input.SetTriggerResistance(aq::hid::PadAxis::LTrigger, 0.0f, 0.0f);
			input.SetTriggerResistance(aq::hid::PadAxis::RTrigger, 0.0f, 0.0f);
		}


		void InGameState::ResetCastView()
		{
			// 自動確認用。書式は固定(14 §6.0)。
			if (castViewActive_) { aq::StartupMarkf("[md] scene: light=1.00 dt max=%.1f", static_cast<double>(castViewMaxDt_ * 1000.0f)); }
			castViewActive_ = false;
			castViewMaxDt_  = 0.0f;
			for (float& veil : veils_) { veil = 0.0f; }
			boltMagic_      = -1;
			blastTime_      = -1.0f;
			DungeonFlow::SetSceneLightScale(1.0f);
			ecs::DungeonCameraSystem::WidenMainCamera(0.0f);
			if (auto* torches = aq::ecs::EntityContext::Get().GetSystem<ecs::TorchLightSystem>()) {
				torches->SetTorchScale(1.0f);
				torches->SetMagicLight(aq::math::Vector3::Zero, aq::math::Vector3::Zero, 0.0f, 0.0f);
			}
		}


		void InGameState::UpdateCastView(const ecs::DungeonSessionComponent& session, const float dt)
		{
			auto&       context   = aq::ecs::EntityContext::Get();
			const auto* cast      = context.GetComponent<ecs::MagicCastComponent>(session.playerHandle);
			const auto* mover     = context.GetComponent<ecs::MoverComponent>(session.playerHandle);
			const auto* transform = context.GetComponent<aq::ecs::TransformComponent>(session.playerHandle);
			auto*       torches   = context.GetSystem<ecs::TorchLightSystem>();
			if (cast == nullptr || mover == nullptr || transform == nullptr || torches == nullptr || !session.magicTable) { return; }

			const auto& magics = session.magicTable->magics;
			const auto  smooth = [](const float t)
				{
					const float x = std::clamp(t, 0.0f, 1.0f);
					return x * x * (3.0f - 2.0f * x);
				};

			float             dark      = 0.0f;   // 部屋の暗さ(0〜1)
			float             night     = CAST_SCENE_DARK;   // 一番暗いときの部屋の明るさ
			float             frost     = 0.0f;   // 画面の縁に張る霜と、包む闇の濃さ
			float             gloom     = 0.0f;
			float             blaze     = 0.0f;   // 炎と稲光
			float             volt      = 0.0f;
			float             widen     = 0.0f;   // 画角を広げる量 [度]
			float             intensity = 0.0f;   // 魔法の光
			int32_t           magic     = -1;
			aq::math::Vector3 position  = transform->position;

			if (cast->IsCasting()) {
				// 唱えている間: 手の光が育ち、放つ直前に縮む。
				magic = cast->magicIndex;
				const bool  grand = magics[static_cast<uint32_t>(magic)].level >= MAGIC_LEVEL_COUNT;
				const float grow  = smooth(cast->elapsed / (cast->duration * CAST_GROW_RATE));
				const float shut  = smooth((cast->elapsed - (cast->duration - CAST_SHUT_TIME)) / CAST_SHUT_TIME);
				dark       = grand ? grow : 0.0f;
				if (grand && magics[static_cast<uint32_t>(magic)].attribute == "Dark") {
					night = NIGHT_SCENE_DARK;
					gloom = 0.45f * grow;
				}
				intensity  = (grand ? CAST_LIGHT_GRAND : CAST_LIGHT_MID) * grow * (1.0f - 0.8f * shut);
				position.x += std::sin(mover->yaw) * 0.4f;
				position.y += 1.7f;
				position.z += std::cos(mover->yaw) * 0.4f;
			} else if (cast->releasedIndex >= 0 && cast->releasedTime < CalcReleaseViewTime(magics[static_cast<uint32_t>(cast->releasedIndex)])) {
				// 放った後: 弾けた光が引き、少し遅れて部屋が明るくなる。
				magic = cast->releasedIndex;
				const MagicDef& def   = magics[static_cast<uint32_t>(magic)];
				const bool      grand = def.level >= MAGIC_LEVEL_COUNT;
				const float     time  = cast->releasedTime;
				const float     ahead = (def.shape == MagicShape::Beam || def.shape == MagicShape::Cone) ? def.range * 0.35f : 0.3f;
				dark       = grand ? 1.0f - smooth((time - RELEASE_DARK_HOLD) / (RELEASE_VIEW_TIME - RELEASE_DARK_HOLD)) : 0.0f;
				intensity  = (grand ? RELEASE_LIGHT_GRAND : RELEASE_LIGHT_MID) * std::exp(-time * (grand ? 2.4f : 5.0f)) * (1.0f - smooth((time - 1.0f) / (RELEASE_VIEW_TIME - 1.0f)));
				widen      = grand ? RELEASE_WIDEN_DEG * smooth(time / 0.05f) * (1.0f - smooth((time - 0.05f) / 0.55f)) : 0.0f;
				position.x += std::sin(mover->yaw) * ahead;
				position.y += 2.0f;
				position.z += std::cos(mover->yaw) * ahead;

				// 炎の極大魔法: 部屋が燃えている間は、揺れる炎の光で照らし続け、画面の下から炎が舐める。
				if (grand && def.attribute == "Fire") {
					const float fade    = smooth((time - 1.3f) / (STORM_VIEW_TIME - 1.3f));
					const float flicker = 1.0f + 0.10f * std::sin(time * 23.0f) + 0.07f * std::sin(time * 41.0f);
					dark      = 1.0f - fade;
					blaze     = smooth(time / 0.25f) * (1.0f - fade) * flicker * 0.85f;
					intensity = std::max(RELEASE_LIGHT_GRAND * std::exp(-time * 1.6f), BURN_LIGHT) * flicker * (1.0f - fade);
				}

				// 雷の極大魔法: 3 回だけ強く光る(放った瞬間・途中・最後の特大の雷)。続けて点滅させない。
				if (grand && def.attribute == "Thunder") {
					const float fade = smooth((time - 1.4f) / (STORM_VIEW_TIME - 1.4f));
					float       peak = 0.0f;
					for (const StormFlash& flash : STORM_FLASHES) {
						if (time >= flash.time) { peak = std::max(peak, flash.power * std::exp(-(time - flash.time) * 4.5f)); }
					}
					dark      = 1.0f - fade;
					volt      = std::min(1.0f, peak * 1.4f) * (1.0f - fade);
					intensity = (STORM_LIGHT + STORM_FLASH_LIGHT * peak) * (1.0f - fade);
					widen     = RELEASE_WIDEN_DEG * peak;
				}

				// 氷の極大魔法: 凍っている間は青い光に沈め、画面の縁に霜を張る。砕けたら引く。
				if (grand && def.attribute == "Ice") {
					const float thaw = smooth((time - FREEZE_TIME) / (FREEZE_VIEW_TIME - FREEZE_TIME));
					frost     = smooth(time / 0.45f) * (1.0f - thaw);
					dark      = 1.0f - thaw;
					intensity = std::max(RELEASE_LIGHT_GRAND * std::exp(-time * 2.4f), FREEZE_LIGHT * (1.0f - thaw))
					          + ((time >= FREEZE_TIME) ? RELEASE_LIGHT_MID * std::exp(-(time - FREEZE_TIME) * 5.0f) : 0.0f);
					if (time >= FREEZE_TIME) { widen = 0.5f * RELEASE_WIDEN_DEG * (1.0f - smooth((time - FREEZE_TIME) / 0.4f)); }
				}
			}

			// 爆発する弾: 飛んでいる間はまわりを照らし、消えたらそこで弾ける。
			int32_t boltMagic = -1;
			aq::ecs::Foreach<ecs::ProjectileComponent, aq::ecs::TransformComponent>(
				[&](const aq::ecs::Entity&, ecs::ProjectileComponent* projectile, aq::ecs::TransformComponent* bolt)
				{
					if (projectile->blast <= 0.0f || projectile->consumed) { return; }
					boltMagic     = projectile->magicIndex;
					boltPosition_ = bolt->position;
				});
			if (boltMagic_ >= 0 && boltMagic < 0) {
				blastTime_  = 0.0f;
				blastMagic_ = boltMagic_;
			}
			boltMagic_ = boltMagic;
			if (boltMagic >= 0) {
				magic     = boltMagic;
				intensity = CAST_LIGHT_GRAND;
				position  = boltPosition_;
				if (IsDarkGrand(magics[static_cast<uint32_t>(boltMagic)])) {
					// 黒い穴が進む間は、部屋の光が吸われたまま。
					dark  = 1.0f;
					night = NIGHT_SCENE_DARK;
					gloom = 0.55f;
				}
			} else if (blastTime_ >= 0.0f) {
				blastTime_ += dt;
				if (IsDarkGrand(magics[static_cast<uint32_t>(blastMagic_)]) && blastTime_ < ENGULF_TIME + BLAST_VIEW_TIME) {
					// 闇が飲み込む: 部屋も画面も闇に沈み、潰れた所で弾けて、ゆっくり明るくなる。
					const float after = blastTime_ - ENGULF_TIME;
					magic      = blastMagic_;
					night      = NIGHT_ENGULF_DARK;
					dark       = 1.0f - smooth((after - 0.25f) / (BLAST_VIEW_TIME - 0.25f));
					gloom      = (after < 0.0f) ? 0.55f + 0.45f * smooth(blastTime_ / 0.40f) : 1.0f - smooth(after / 0.30f);
					intensity  = (after < 0.0f) ? 0.9f : 1.3f * RELEASE_LIGHT_GRAND * std::exp(-after * 3.5f) * (1.0f - smooth((after - 0.5f) / (BLAST_VIEW_TIME - 0.5f)));
					widen      = (after < 0.0f) ? -4.0f * smooth(blastTime_ / ENGULF_TIME) : 8.0f * (1.0f - smooth(after / 0.5f));
					position   = boltPosition_;
					position.y += 0.6f;
				} else if (blastTime_ < BLAST_VIEW_TIME) {
					const bool grand = magics[static_cast<uint32_t>(blastMagic_)].level >= MAGIC_LEVEL_COUNT;
					magic      = blastMagic_;
					intensity  = (grand ? RELEASE_LIGHT_GRAND : RELEASE_LIGHT_MID) * std::exp(-blastTime_ * 4.0f) * (1.0f - smooth((blastTime_ - 0.5f) / (BLAST_VIEW_TIME - 0.5f)));
					position   = boltPosition_;
					position.y += 0.6f;
				} else {
					blastTime_ = -1.0f;
				}
			}

			if (magic < 0) {
				if (castViewActive_) { ResetCastView(); }
				return;
			}

			castViewActive_ = true;
			castViewMaxDt_  = std::max(castViewMaxDt_, dt);
			const aq::math::Vector4 color = MagicIconColor(GetMagicCell(magics[static_cast<uint32_t>(magic)]));
			DungeonFlow::SetSceneLightScale(1.0f + (night - 1.0f) * dark);
			ecs::DungeonCameraSystem::WidenMainCamera(widen);
			torches->SetTorchScale(1.0f + (night - 1.0f) * dark);
			veils_[static_cast<int32_t>(HudVeil::Frost)] = frost;
			veils_[static_cast<int32_t>(HudVeil::Dark)]  = gloom;
			veils_[static_cast<int32_t>(HudVeil::Fire)]  = blaze;
			veils_[static_cast<int32_t>(HudVeil::Volt)]  = volt;
			torches->SetMagicLight(position, aq::math::Vector3(color.x, color.y, color.z), intensity, MAGIC_LIGHT_RANGE);
		}


		void InGameState::StopChargeSound(const MagicTable* magicTable, const char* reason, const float fadeSeconds)
		{
			if (chargeMagic_ < 0) { return; }

			if (chargeSound_.IsValid() && aq::sound::SoundEngine::IsAvailable()) { aq::sound::SoundEngine::Get().FadeOut(chargeSound_, fadeSeconds); }
			// 自動確認用。書式は固定(14 §5.4)。
			aq::StartupMarkf("[md] sound: stop magic=%s reason=%s",
			                 (magicTable != nullptr) ? magicTable->magics[static_cast<uint32_t>(chargeMagic_)].id.c_str() : "?", reason);
			chargeMagic_ = -1;
			chargeSound_ = {};
		}


		void InGameState::UpdateMagicSound(const ecs::DungeonSessionComponent& session, const bool resultDecided)
		{
			auto&       context = aq::ecs::EntityContext::Get();
			const auto* cast    = context.GetComponent<ecs::MagicCastComponent>(session.playerHandle);
			auto*       sound   = context.GetSingletonComponent<ecs::MagicSoundComponent>();
			if (cast == nullptr || sound == nullptr || !session.magicTable) { return; }

			const auto& magics = session.magicTable->magics;

			// 詠唱の音を先に消す(放ったフレームは、放った音と入れ替わる)。
			if (resultDecided) {
				StopChargeSound(session.magicTable.get(), "Result", CHARGE_FADE_CANCEL);
			} else if (cast->magicIndex != chargeMagic_) {
				const bool released = cast->releasedIndex == chargeMagic_ && cast->releasedTime <= 0.0f;   // 放ったフレームは 0
				StopChargeSound(session.magicTable.get(), released ? "Release" : "Cancel", released ? CHARGE_FADE_RELEASE : CHARGE_FADE_CANCEL);
			}

			ecs::MagicSoundEvent event;
			while (sound->Pop(event)) {
				if (event.magicIndex < 0 || event.magicIndex >= static_cast<int32_t>(magics.size())) { continue; }
				const MagicDef& def = magics[static_cast<uint32_t>(event.magicIndex)];
				const bool      hit = event.kind == ecs::MagicSoundKind::Hit;
				PlayMagicSound(hit ? def.sound.hit : def.sound.cast, hit ? "hit" : "cast", def.id);
			}

			if (!resultDecided && cast->IsCasting() && chargeMagic_ < 0) {
				const MagicDef& def = magics[static_cast<uint32_t>(cast->magicIndex)];
				chargeMagic_ = cast->magicIndex;
				chargeSound_ = PlayMagicSound(def.sound.charge, "charge", def.id);
			}
		}


		void InGameState::UpdateNotifications(const ecs::DungeonSessionComponent& session, const float dt)
		{
			// 1. 時間切れの行を除く(古い順を保って詰める)。
			int32_t kept = 0;
			for (int32_t i = 0; i < noticeCount_; ++i) {
				notices_[i].age       += dt;
				notices_[i].remaining -= dt;
				if (notices_[i].remaining <= 0.0f) { continue; }
				if (kept != i) { notices_[kept] = std::move(notices_[i]); }
				++kept;
			}
			noticeCount_ = static_cast<uint8_t>(kept);

			// 2. 未読の通知を取り出して下に足す。行が埋まっていたら一番古い行を押し出す。
			//    読む側の位置を進めるのはメインスレッドのここだけ(02 §7)。
			auto* notification = aq::ecs::EntityContext::Get().GetComponent<ecs::NotificationComponent>(session.playerHandle);
			if (notification == nullptr) { return; }

			while (const ecs::Notification* item = notification->Front()) {
				const bool castFailed = (item->kind == ecs::NotificationKind::CastFailed);
				if (castFailed) { castDenied_ = true; }
				if (item->kind == ecs::NotificationKind::MpRestored) { mpRestored_ = true; }

				// ジャスト回避は通知欄に出さず、画面の縁の光で出す(12 §2.3)。
				if (item->kind == ecs::NotificationKind::JustDodge) {
					justDodged_ = true;
					notification->Pop();
					continue;
				}

				// 新しい魔法は通知欄に出さず、獲得の演出で出す(11 §18.4)。
				if (item->kind == ecs::NotificationKind::MagicAcquired) {
					acquiredMagic_ = item->magicIndex;
					acquiredSlot_  = item->slot;
					notification->Pop();
					continue;
				}

				// 撃てない通知は連打で同じ行が並ぶので、一番下が同じ文なら足さずに残り時間だけ延ばす。
				if (castFailed && noticeCount_ > 0 && notices_[noticeCount_ - 1].text == item->text) {
					notices_[noticeCount_ - 1].remaining = NOTIFICATION_LIFETIME;
					notification->Pop();
					continue;
				}

				if (noticeCount_ >= HUD_NOTIFICATION_COUNT) {
					for (int32_t i = 1; i < noticeCount_; ++i) { notices_[i - 1] = std::move(notices_[i]); }
					--noticeCount_;
				}
				HudNotice& notice = notices_[noticeCount_];
				notice.text      = item->text;
				notice.id        = ++noticeSerial_;
				notice.age       = 0.0f;
				notice.remaining = NOTIFICATION_LIFETIME;
				++noticeCount_;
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


		void InGameState::UpdateMagicMenu(DungeonFlow& flow, const ecs::DungeonSessionComponent& session, const bool resultDecided, const float dt)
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
				if (resultDecided || !input.IsTriggered(GameAction::MagicMenu)) { return; }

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

			// 閉じる動きの途中は入力を読まない。終わったら Pop し、同時にゲームを動かす。
			if (menuClosing_) {
				if (!menu->IsCloseFinished()) { return; }
				menuClosing_ = false;
				menuOpen_    = false;
				flow.SetGameplayPaused(false);
				screens.Pop();   // 後ろの HUD は、Pop で HudScreen::OnResume が出し始める
				aq::StartupMark("[md] menu: close");
				return;
			}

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
					// そのスロットの魔法のマスから始める(空のスロットなら、最初に手に入れた魔法のマス)。
					const int32_t current = (inventory.slots[menuSlotCursor_] >= 0) ? inventory.slots[menuSlotCursor_] : inventory.owned[0];
					menuOwnedCursor_ = static_cast<uint8_t>(std::max(0, GetMagicCell(session.magicTable->magics[static_cast<uint32_t>(current)])));
					menuFocus_       = MAGIC_MENU_FOCUS_OWNED;
				} else if (input.IsTriggered(GameAction::Attack)) {
					const int32_t magicIndex = inventory.slots[menuSlotCursor_];
					if (rules::ClearSlot(inventory, menuSlotCursor_)) {
						if (magicIndex >= 0) {
							menu->PlayClear(menuSlotCursor_, GetMagicCell(session.magicTable->magics[static_cast<uint32_t>(magicIndex)]));
						}
						aq::StartupMarkf("[md] menu: clear slot=%d", static_cast<int32_t>(menuSlotCursor_) + 1);
					}
				} else if (back) {
					menuClosing_ = true;
					menu->BeginClose();
					return;
				}
			} else {
				// カーソルはマスの番号(属性 × 段階)。持っていないマスにも動ける(何が足りないかを見る)。
				static constexpr int32_t count = MAGIC_MENU_OWNED_COUNT;
				if (moveX != 0) {
					// 左右: 1 マス(端は、押し直しなら回り込み、長押しの繰り返しなら止まる)
					const int32_t next = static_cast<int32_t>(menuOwnedCursor_) + moveX;
					if (!(repeatX && (next < 0 || next >= count))) {
						menuOwnedCursor_ = static_cast<uint8_t>((next + count) % count);
					}
				} else if (move != 0) {
					// 上下: 1 行(列数だけ動く。行の先が無ければ動かない)
					const int32_t target = static_cast<int32_t>(menuOwnedCursor_) + move * MAGIC_MENU_OWNED_COLS;
					if (target >= 0 && target < count) { menuOwnedCursor_ = static_cast<uint8_t>(target); }
				}
				const int32_t magicIndex = session.magicTable->FindByCell(menuOwnedCursor_);
				const bool    owned      = magicIndex >= 0 && rules::FindOwned(inventory, magicIndex) >= 0;
				if (input.IsTriggered(GameAction::Confirm) && !owned) {
					// 持っていない魔法はセットできない。欄も移らない(14 §3.4)。
					aq::StartupMarkf("[md] menu: deny cell=%d", static_cast<int32_t>(menuOwnedCursor_));
				} else if (input.IsTriggered(GameAction::Confirm)) {
					if (rules::AssignSlot(inventory, menuSlotCursor_, magicIndex)) { menu->PlayAssign(menuOwnedCursor_, menuSlotCursor_); }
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
			// 通知は HUD が出ていなくても取り出す(リングに溜めたままにしない)。メニューと終了の確認の間は時間を進めない
			// (HUD を見ていないうちに消えないように。11 §18.3)。
			if (session != nullptr) {
				UpdateNotifications(*session, (menuOpen_ || quitConfirm_.IsOpen()) ? 0.0f : dt);

				// ゲーム終了の確認を先に処理し、扱ったフレームは魔法メニューの入力を読まない(1 回の押下で 1 段だけ。11 §6.1)。
				const bool resultDecided = (result != nullptr && result->result != ecs::DungeonResult::None);
				if (!UpdateQuitConfirm(flow, resultDecided)) {
					UpdateMagicMenu(flow, *session, resultDecided, dt);
				}

				// 魔法メニューか終了の確認を開いている間は、経過時間・波ゲージの時間を進めない(11 §4.3・§6.3)。
				const bool paused = menuOpen_ || quitConfirm_.IsOpen();
				if (!paused) {
					elapsed_ += dt;
					UpdateCastView(*session, dt);
				}
				if (auto* hud = dynamic_cast<HudScreen*>(screens.Top())) {
					// 開いたフレームは Push の反映待ちで Top がまだ HUD なので、ここで止める(11 §4.3)。
					modelWait_ += dt;
					if (flow.IsPlayerModelReady() || modelWait_ >= MODEL_WAIT_SECONDS) { hud->SetWorldReady(); }
					if (castDenied_) {
						hud->ShakeSlot();
						castDenied_ = false;
					}
					if (mpRestored_) {
						hud->FlashMp();
						mpRestored_ = false;
					}
					if (justDodged_) {
						hud->FlashJust();
						// 先に読んであるので、ここの Load は同じものを返すだけ。
						if (session->growth && !session->growth->dodge.justSound.empty() && aq::sound::SoundEngine::IsAvailable()) {
							const auto clip = aq::res::ResourceManager::Get().Load<aq::sound::SoundClip>(session->growth->dodge.justSound.c_str());
							const bool ready = clip && clip->IsCompleted();
							if (ready) { aq::sound::SoundEngine::Get().Play(clip, aq::sound::SoundBusId::SE); }
							// 自動確認用。書式は固定(12 §4)。
							aq::StartupMarkf("[md] sound: just ready=%d voices=%u", ready ? 1 : 0, aq::sound::SoundEngine::Get().GetActiveVoiceCount());
						}
						justDodged_ = false;
					}
					// スロットの表示を更新する前に始める(先に更新すると、飛ぶ前のアイコンが 1 フレーム出る)。
					if (acquiredMagic_ >= 0 && session->magicTable
					    && acquiredMagic_ < static_cast<int32_t>(session->magicTable->magics.size())) {
						const MagicDef& def = session->magicTable->magics[static_cast<uint32_t>(acquiredMagic_)];
						HudAcquire acquire;
						acquire.name      = def.name;
						acquire.iconIndex = GetMagicCell(def);
						acquire.slot      = acquiredSlot_;
						acquire.grand     = def.level >= MAGIC_LEVEL_COUNT;
						hud->PlayAcquire(acquire);
						acquiredMagic_ = -1;
					}
					hud->SetVeils(veils_);
					UpdateHud(*hud, *session, paused, paused ? 0.0f : dt);
					hud->SetNotifications(notices_, noticeCount_);
				}

				// 音は最後。このフレームに鳴らしたものも含めて、メニューと終了の確認の間は止める(PauseBus は今鳴っているものだけを止める。14 §5.4)。
				UpdateMagicSound(*session, resultDecided);
				if (paused != soundPaused_ && aq::sound::SoundEngine::IsAvailable()) {
					soundPaused_ = paused;
					if (paused) { aq::sound::SoundEngine::Get().PauseBus(aq::sound::SoundBusId::SE); }
					else        { aq::sound::SoundEngine::Get().ResumeBus(aq::sound::SoundBusId::SE); }
					aq::StartupMarkf("[md] sound: paused=%d", paused ? 1 : 0);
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
				SetScreenCover(0.0f);
				screens.Replace(SCREEN_LOADING);
				flow.ChangeState(std::make_unique<LoadingState>());
			} else {
				screens.Replace(SCREEN_TITLE);
				flow.ChangeState(std::make_unique<TitleState>());
			}
		}
	}
}
