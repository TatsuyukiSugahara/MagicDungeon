#include "stdafx.h"
#include "PlayerControlSystem.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include "ECS/MagicFxHelper.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/PlayerAnimationSystem.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Dodge.h"
#include "Rules/GridCollision.h"
#include "Rules/Magic.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** これより小さい入力は無視する(スティックの遊び) */
				static constexpr float MOVE_INPUT_DEAD_ZONE = 0.1f;

				/** 無敵時間の点滅の周期 [秒](前半は見せ、後半は隠す) */
				static constexpr float INVINCIBLE_BLINK_PERIOD = 0.12f;

				/** 弾を出す位置: 主人公の足元からの高さ(胸のあたり)と、前方への距離 [m] */
				static constexpr float PROJECTILE_SPAWN_HEIGHT  = 1.0f;
				static constexpr float PROJECTILE_SPAWN_FORWARD = 0.6f;

				/** 範囲の魔法の演出(平たい箱)の厚み [m]・中心の高さ [m](床の上面 Y = 0 のすぐ上) */
				static constexpr float MAGIC_EFFECT_THICKNESS = 0.05f;
				static constexpr float MAGIC_EFFECT_HEIGHT    = 0.06f;

				/** 唱えている間の動き(14 §1): 2 段階目までの歩く速さの倍率と、足を止める 3 段階目の向きを変える速さ [度/秒] */
				static constexpr float   CAST_WALK_RATE      = 0.4f;
				static constexpr float   CAST_TURN_SPEED     = 240.0f;
				static constexpr int32_t CAST_ROOTED_LEVEL   = 3;

				/** 扇の極大魔法が壁に残す痕の数(真正面の 1 つとは別に、扇の中へ等間隔。14 §5.1) */
				static constexpr int32_t GRAND_MARK_COUNT = 8;

				/** 光線の先の演出を、壁から離す距離 [m] */
				static constexpr float BEAM_HIT_GAP = 0.8f;

				/** 詠唱の終わりの時刻を、フレームの端数で 1 コマ遅らせないための余裕 [秒] */
				static constexpr float CAST_TIME_EPSILON = 1.0e-4f;

				/** 度 → ラジアン */
				static constexpr float DEG_TO_RAD = 3.14159265f / 180.0f;

				/** 回避の終わり際に押した攻撃・魔法を、終わってから覚えておく時間 [秒](12 §2.1) */
				static constexpr float DODGE_ACTION_KEEP_TIME = 0.2f;

				/** 通常攻撃・魔法のアニメの長さ [秒](Tools/WitchRig/rig_witch.py の Attack 20 コマ・Cast 25 コマ、30 コマ/秒) */
				static constexpr float ATTACK_ANIM_SEC = 20.0f / 30.0f;
				static constexpr float CAST_ANIM_SEC   = 25.0f / 30.0f;

				/** 詠唱のアニメの長さ [秒](Tools/WitchRig/make_cast.py)。放つコマ(18 / 45)が castTime 0.6 / 1.5 秒に合わせてある */
				static constexpr float CAST_MID_ANIM_SEC   = 36.0f / 30.0f;
				static constexpr float CAST_GRAND_ANIM_SEC = 68.0f / 30.0f;


				/**
				 * デバッグ用の MP 無限(環境変数 MD_DEBUG_INFINITE_MP が設定されていれば有効)。魔法を撃っても MP を減らさない
				 * (MP 不足で撃てなくならない)。見た目の確認で魔法を撃ち続けるため。最初に読んだときにログを 1 行出す(README のデバッグ用の設定)
				 */
				bool IsDebugInfiniteMp()
				{
					static const bool enabled = []()
						{
							const bool on = std::getenv("MD_DEBUG_INFINITE_MP") != nullptr;
							if (on) { aq::StartupMark("[md] debug: infinite mp=1"); }
							return on;
						}();
					return enabled;
				}


				/** 通常攻撃・魔法が成立したときに、先頭からの再生を頼む */
				void RequestActionAnim(PlayerComponent& player, const char* name, const float seconds)
				{
					player.actionAnimHash      = aqHash32(name);
					player.actionAnimTime      = seconds;
					player.actionAnimRequested = true;
				}


				/** 詠唱をやめる(14 §3.1)。MP も再使用待ちも減らない。演出は EffectSystem が消す */
				void CancelCast(MagicCastComponent& cast, const char* reason, const int32_t mp)
				{
					if (!cast.IsCasting()) { return; }

					// 自動確認用。書式は固定(14 §6.0)。
					aq::StartupMarkf("[md] cast: cancel reason=%s elapsed=%.3f mp=%d", reason, static_cast<double>(cast.elapsed), mp);
					cast.magicIndex = -1;
					cast.elapsed    = 0.0f;
				}


				/** 結果が出ていたら詠唱をやめる。一時停止だけのときは、そのまま止めておく(14 §3.1) */
				void CancelCastOnResult()
				{
					const auto* result = aq::ecs::EntityContext::Get().GetSingletonComponent<const DungeonResultComponent>();
					if (result == nullptr || result->result == DungeonResult::None) { return; }

					aq::ecs::Foreach<MagicCastComponent, PlayerStatsComponent>([](const aq::ecs::Entity&, MagicCastComponent* cast, PlayerStatsComponent* stats)
						{
							CancelCast(*cast, "Result", stats->mp);
						});
				}


				/** yaw を goal へ、近い方の向きに maxStep [rad] まで回す */
				float TurnToward(const float yaw, const float goal, const float maxStep)
				{
					const float diff = std::remainder(goal - yaw, 360.0f * DEG_TO_RAD);
					return yaw + std::clamp(diff, -maxStep, maxStep);
				}


				/** 止まっている間(一時停止・結果が出たあと)は、回避の終わり際に覚えた攻撃・魔法を消す(閉じた直後に勝手に出さない。12 §2.1) */
				void ClearDodgeActionBuffer()
				{
					aq::ecs::Foreach<DodgeComponent>([](const aq::ecs::Entity&, DodgeComponent* dodge)
						{
							dodge->attackBuffer = 0.0f;
							dodge->castBuffer   = 0.0f;
						});
				}


				/** 止まっている間(一時停止・結果が出たあと)は点滅を止め、主人公を見える状態にする */
				void ShowPlayer()
				{
					aq::ecs::Foreach<PlayerComponent, aq::ecs::SkeletalMeshComponent>(
						[](const aq::ecs::Entity&, PlayerComponent*, aq::ecs::SkeletalMeshComponent* skeletalMesh)
						{
							skeletalMesh->SetVisible(true);
						});
				}


				/** 攻撃の通し番号を 1 進める(0 は「当たっていない」に使うので飛ばす) */
				uint32_t NextSerial(const uint32_t serial)
				{
					return (serial == UINT32_MAX) ? 1 : serial + 1;
				}


				/** ログに出す形の名前(書式は固定。05) */
				const char* GetShapeName(const MagicShape shape)
				{
					switch (shape) {
					case MagicShape::Projectile: return "Projectile";
					case MagicShape::Cone:       return "Cone";
					case MagicShape::Nova:       return "Nova";
					case MagicShape::Beam:       return "Beam";
					default:                     return "?";
					}
				}


				/**
				 * 弾の作成を遅延コマンドで積む(System の中では CreateEntity しない。02 §6)。
				 * 作られるのはこのフレームの System がすべて終わったあと(02 §0)なので、撃った次のフレームから飛ぶ。
				 * 見た目は、fx.body があればそのパーティクル(箱は付けない。06 D-5)、なければ属性色の小さな箱(大きさは radius × 2)。
				 */
				void RequestProjectile(const MagicDef& def, const int32_t magicIndex, const Attribute attribute,
				                       const aq::math::Vector4& color, const float magicStat,
				                       const aq::math::Vector3& position, const float yaw)
				{
					const float             dirX  = std::sin(yaw);
					const float             dirZ  = std::cos(yaw);
					const float             size  = def.radius * 2.0f;
					const float             power = def.power;
					const float             speed = def.speed;
					const float             range = def.range;
					const float             rad   = def.radius;
					const float             blast = def.blast;

					// 弾の中身(箱の弾とパーティクルの弾で同じ)
					auto setupProjectile = [=](ProjectileComponent* projectile)
					{
						projectile->magicIndex     = magicIndex;
						projectile->attribute      = attribute;
						projectile->power          = power;
						projectile->magicStat      = magicStat;
						projectile->velocityX      = dirX * speed;
						projectile->velocityZ      = dirZ * speed;
						projectile->radius         = rad;
						projectile->remainingRange = range;
						projectile->blast          = blast;
						projectile->consumed       = false;
					};

					if (def.fx.body.IsSet()) {
						const std::string file = def.fx.body.file;
						aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::ParticleEmitterComponent, ProjectileComponent>(
							[=](aq::ecs::Entity entity)
							{
								auto* transform  = entity.GetComponent<aq::ecs::TransformComponent>();
								auto* emitter    = entity.GetComponent<aq::ecs::ParticleEmitterComponent>();
								auto* projectile = entity.GetComponent<ProjectileComponent>();
								if (transform == nullptr || emitter == nullptr || projectile == nullptr) { return; }

								transform->position = position;
								transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
								emitter->SetAsset(file.c_str());
								setupProjectile(projectile);
							});
						aq::StartupMarkf("[md] fx: spawn kind=body magic=%s", def.id.c_str());
						return;
					}

					aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::BoxStaticMeshComponent, ProjectileComponent>(
						[=](aq::ecs::Entity entity)
						{
							auto* transform  = entity.GetComponent<aq::ecs::TransformComponent>();
							auto* mesh       = entity.GetComponent<aq::ecs::BoxStaticMeshComponent>();
							auto* projectile = entity.GetComponent<ProjectileComponent>();
							if (transform == nullptr || mesh == nullptr || projectile == nullptr) { return; }

							transform->position = position;
							transform->scale.Set(size, size, size);
							transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
							mesh->SetColor(color);
							setupProjectile(projectile);
						});
				}


				/** MP を毎秒 mpRegenPerSec 回復する(01 §2.2。戦闘中も回復する)。上限は maxMp。端数は持ち越す */
				void RegenerateMp(PlayerStatsComponent& stats, const float regenPerSec, const float dt)
				{
					if (stats.mp >= stats.maxMp) {
						stats.mp           = stats.maxMp;
						stats.mpRegenCarry = 0.0f;
						return;
					}

					stats.mpRegenCarry += regenPerSec * dt;
					if (stats.mpRegenCarry < 1.0f) { return; }

					const int32_t gained = static_cast<int32_t>(std::floor(stats.mpRegenCarry));
					stats.mpRegenCarry -= static_cast<float>(gained);
					stats.mp            = std::min(stats.maxMp, stats.mp + gained);
				}


				/** スロットの切り替え(直接指定・前後。前後はスロット 0〜2 を巡回する)。変わったらログを出す */
				void SelectSlot(rules::MagicInventory& inventory, const PlayerInputComponent& playerInput)
				{
					int32_t selected = inventory.selectedSlot;
					if (playerInput.slotSelect >= 1 && playerInput.slotSelect <= rules::MAGIC_SLOT_COUNT) {
						selected = playerInput.slotSelect - 1;
					} else if (playerInput.slotStep != 0) {
						selected = (selected + playerInput.slotStep % rules::MAGIC_SLOT_COUNT + rules::MAGIC_SLOT_COUNT)
						         % rules::MAGIC_SLOT_COUNT;
					}
					if (selected == inventory.selectedSlot) { return; }

					inventory.selectedSlot = selected;
					// 自動確認用。書式は固定(05)。番号は人間向け(1〜3)。
					aq::StartupMarkf("[md] slot: selected=%d", selected + 1);
				}
			}


			void PlayerControlSystem::Update()
			{
				// 自動確認用: プレイヤーが止まった・動き出したフレームに出す(書式は固定。06 §5)。
				// 一時停止の間もこの System は呼ばれるので、メニューを開いている間に時限が切れた場合も出る。
				{
					auto& context = aq::ecs::EntityContext::Get();
					aq::ecs::Foreach<PlayerComponent, aq::ecs::TransformComponent>(
						[&context](const aq::ecs::Entity& entity, PlayerComponent* player, aq::ecs::TransformComponent* transform)
						{
							const bool frozen = context.IsFrozen(entity.GetHandle());
							if (frozen == player->wasFrozen) { return; }

							player->wasFrozen = frozen;
							aq::StartupMarkf("[md] hitstop-state: player frozen=%d t=%.4f dt=%.4f pos=(%.3f,%.3f)",
							                 frozen ? 1 : 0,
							                 static_cast<double>(aq::Engine::GetTotalTime()),
							                 static_cast<double>(aq::Engine::GetDeltaTime()),
							                 static_cast<double>(transform->position.x),
							                 static_cast<double>(transform->position.z));
						});
				}

				if (!IsGameplayActive()) {
					CancelCastOnResult();
					ShowPlayer();
					ClearDodgeActionBuffer();
					return;
				}

				const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->growth) { return; }

				const MeleeDef        melee           = session->growth->melee;
				const DodgeDef        dodgeDef        = session->growth->dodge;
				const float           regenPerSec     = session->growth->mpRegenPerSec;
				const MagicTable*     magicTable      = session->magicTable.get();
				const AttributeTable* attributeTable  = session->attributeTable.get();
				const auto&           magicAttributes = session->magicAttributes;
				const float           dt              = aq::Engine::GetDeltaTime();

				// 移動はカメラの向き基準(TPS 視点)。カメラの向きは DungeonCameraSystem が書く(1 フレーム前の値を読む)。
				float cameraYaw = 0.0f;
				aq::ecs::Foreach<DungeonCameraComponent>([&cameraYaw](const aq::ecs::Entity&, DungeonCameraComponent* camera)
					{
						cameraYaw = camera->yaw;
					});
				const float forwardX = std::sin(cameraYaw);
				const float forwardZ = std::cos(cameraYaw);
				const float rightX   = std::cos(cameraYaw);
				const float rightZ   = -std::sin(cameraYaw);

				// 止まっている(ヒットストップの)間は入力・クールダウン・MP 回復・無敵時間を進めない(06 §4)
				aq::ecs::ForeachActive<PlayerComponent, PlayerInputComponent, MoverComponent, PlayerStatsComponent, AttackIntentComponent,
				                       MagicInventoryComponent, NotificationComponent, DodgeComponent, aq::ecs::TransformComponent,
				                       aq::ecs::SkeletalMeshComponent>(
					[&](const aq::ecs::Entity& entity, PlayerComponent* player, PlayerInputComponent* playerInput, MoverComponent* mover,
					    PlayerStatsComponent* stats, AttackIntentComponent* intent, MagicInventoryComponent* magicInventory,
					    NotificationComponent* notification, DodgeComponent* dodge, aq::ecs::TransformComponent* transform,
					    aq::ecs::SkeletalMeshComponent* skeletalMesh)
					{
						rules::MagicInventory& inventory = magicInventory->inventory;
						auto* cast = entity.GetComponent<MagicCastComponent>();
						if (cast == nullptr) { return; }

						if (cast->releasedIndex >= 0) { cast->releasedTime += dt; }

						// 無敵時間と再使用待ちを減らす。無敵の間は点滅させる(01 §2.4)。
						stats->invincibleTimer = std::fmax(0.0f, stats->invincibleTimer - dt);
						stats->meleeCooldown   = std::fmax(0.0f, stats->meleeCooldown - dt);
						const bool blinkHidden = stats->invincibleTimer > 0.0f
						                      && std::fmod(stats->invincibleTimer, INVINCIBLE_BLINK_PERIOD) < INVINCIBLE_BLINK_PERIOD * 0.5f;
						skeletalMesh->SetVisible(!blinkHidden);

						// 魔法ごとの再使用待ち(01 §2.2。魔法ごとに別に数える)と MP の自然回復。
						for (int32_t i = 0; i < inventory.ownedCount; ++i) {
							inventory.cooldown[i] = std::fmax(0.0f, inventory.cooldown[i] - dt);
						}
						RegenerateMp(*stats, regenPerSec, dt);

						// スロットの切り替え(01 §1)。
						SelectSlot(inventory, *playerInput);

						const float inputX = playerInput->move.x;
						const float inputZ = playerInput->move.y;
						const float amount = std::sqrt(inputX * inputX + inputZ * inputZ);

						// 回避(12 §2.1)。終わり際に押した攻撃・魔法は、待ちが明けるまで少しだけ覚えておく。
						dodge->attackBuffer = std::fmax(0.0f, dodge->attackBuffer - dt);
						dodge->castBuffer   = std::fmax(0.0f, dodge->castBuffer - dt);
						dodge->mpWait       = std::fmax(0.0f, dodge->mpWait - dt);
						if (!dodge->IsActive()) {
							dodge->cooldown = std::fmax(0.0f, dodge->cooldown - dt);
							if (playerInput->dodgeBuffer > 0.0f && dodge->cooldown <= 0.0f) {
								// 向きは今の入力。無ければ押した瞬間の入力。どちらも無ければ、向きを変えずに後ろへ下がる。
								const aq::math::Vector2 move   = (amount >= MOVE_INPUT_DEAD_ZONE) ? playerInput->move : playerInput->dodgeMove;
								const float             length = std::sqrt(move.x * move.x + move.y * move.y);
								dodge->back = length < MOVE_INPUT_DEAD_ZONE;
								if (dodge->back) {
									dodge->dirX = -std::sin(mover->yaw);
									dodge->dirZ = -std::cos(mover->yaw);
								} else {
									dodge->dirX = (rightX * move.x + forwardX * move.y) / length;
									dodge->dirZ = (rightZ * move.x + forwardZ * move.y) / length;
									mover->yaw  = std::atan2(dodge->dirX, dodge->dirZ);
								}
								dodge->elapsed           = 0.0f;
								dodge->startX            = transform->position.x;
								dodge->startZ            = transform->position.z;
								dodge->justDone          = false;
								dodge->attackBuffer      = 0.0f;
								dodge->castBuffer        = 0.0f;
								dodge->animRequested     = true;
								playerInput->dodgeBuffer = 0.0f;
								CancelCast(*cast, "Dodge", stats->mp);

								// 残像。主人公に付いて動き、進む向きの後ろへ流れる。
								RequestFx(dodgeDef.fx.step, FxKind::Dodge, "Dodge", aq::math::Vector3(transform->position.x, 0.0f, transform->position.z),
								          std::atan2(dodge->dirX, dodge->dirZ), entity.GetHandle(), false, true);

								// 自動確認用。書式は固定(05)。
								aq::StartupMarkf("[md] dodge: start dir=(%.2f,%.2f) back=%d pos=(%.3f,%.3f)",
								                 static_cast<double>(dodge->dirX), static_cast<double>(dodge->dirZ), dodge->back ? 1 : 0,
								                 static_cast<double>(transform->position.x), static_cast<double>(transform->position.z));
							}
						}
						if (dodge->IsActive()) {
							// 回避の間は、移動・攻撃・魔法を受け付けない。
							const float speed = (dt > 0.0f) ? rules::CalcDodgeStep(dodgeDef, dodge->elapsed, dt) / dt : 0.0f;
							mover->velocity.Set(dodge->dirX * speed, 0.0f, dodge->dirZ * speed);
							dodge->elapsed += dt;

							if (rules::IsDodgeActionBufferable(dodgeDef, dodge->elapsed)) {
								const float keep = std::fmax(0.0f, dodgeDef.duration - dodge->elapsed) + DODGE_ACTION_KEEP_TIME;
								if (playerInput->attackTriggered) { dodge->attackBuffer = keep; }
								if (playerInput->castTriggered)   { dodge->castBuffer   = keep; }
							}
							if (dodge->elapsed >= dodgeDef.duration) {
								dodge->elapsed  = -1.0f;
								dodge->cooldown = dodgeDef.cooldown;
								aq::StartupMark("[md] dodge: end");
							}
							return;
						}

						// 移動。唱えている間は遅くし、3 段階目は足を止めて向きだけ変える(14 §1)。
						const MagicDef* castDef = (cast->IsCasting() && magicTable != nullptr && cast->magicIndex < static_cast<int32_t>(magicTable->magics.size()))
						                        ? &magicTable->magics[static_cast<uint32_t>(cast->magicIndex)] : nullptr;
						const bool      rooted  = castDef != nullptr && castDef->level >= CAST_ROOTED_LEVEL;
						if (amount < MOVE_INPUT_DEAD_ZONE) {
							mover->velocity = aq::math::Vector3::Zero;
						} else {
							// 入力(右 +X、前 +Y)をカメラの向きでワールドの向きへ回す。
							// 倒し具合で速さを変える(浅く倒すと歩き、深く倒すと走り。PlayerAnimationSystem)。
							// 速さの上限は今のレベルの移動速度(01 §6.1)。
							const float dirX  = rightX * inputX + forwardX * inputZ;
							const float dirZ  = rightZ * inputX + forwardZ * inputZ;
							const float speed = stats->moveSpeed * amount * (rooted ? 0.0f : castDef != nullptr ? CAST_WALK_RATE : 1.0f);
							mover->velocity.Set(dirX / amount * speed, 0.0f, dirZ / amount * speed);

							// 移動入力がある間は移動方向を向く(01 §1)。yaw 0 で +Z を向く。
							const float inputYaw = std::atan2(dirX, dirZ);
							mover->yaw = rooted ? TurnToward(mover->yaw, inputYaw, CAST_TURN_SPEED * DEG_TO_RAD * dt) : inputYaw;
						}

						// 魔法(01 §2.2)。選択中のスロットの魔法を撃つ。Cone / Nova を撃ったフレームは AttackIntent を使うので、
						// 同じフレームの物理攻撃は出さない(AttackIntent は 1 フレームに 1 つ)。
						bool intentUsed = false;
						auto releaseMagic = [&](const MagicDef& def, const int32_t magicIndex, const int32_t ownedIndex, const int32_t slot)
						{
							const int32_t mpCost = static_cast<int32_t>(std::lround(def.mpCost));
							// 主人公が向いている方へ撃つ(移動中は移動の向き、止まっていれば最後に向いていた向き。01 §1)。
							// 物理攻撃と違い、カメラの前方へは向き直らない(2026-12-14 ユーザーの依頼)
							const float castYaw  = mover->yaw;
							const float castDirX = std::sin(castYaw);   // 弾や演出を出す位置も、カメラではなく撃つ向きの前方(壁際で横を向いて撃っても壁の中に出ない)
							const float castDirZ = std::cos(castYaw);
							if (!IsDebugInfiniteMp()) { stats->mp -= mpCost; }   // デバッグの MP 無限なら減らさない
							inventory.cooldown[ownedIndex] = def.cooldown;
							if (auto* sound = aq::ecs::EntityContext::Get().GetSingletonComponent<MagicSoundComponent>()) { sound->Push(magicIndex, MagicSoundKind::Cast); }

							// 属性は読み込みのあとで解いたもの(セッションの magicAttributes)。色は Attribute.json の colors。
							const Attribute attribute = (magicIndex < static_cast<int32_t>(magicAttributes.size()))
							                          ? magicAttributes[static_cast<uint32_t>(magicIndex)]
							                          : Attribute::None;

							const float             px    = transform->position.x;
							const float             pz    = transform->position.z;
							const aq::math::Vector4 color = GetAttributeColor(attributeTable, attribute);

							// 撃った瞬間の手元のエフェクト(07。形によらず、弾を出す位置と同じ胸のあたり)。
							RequestFx(def.fx.cast, FxKind::Cast, def.id.c_str(),
							          aq::math::Vector3(px + castDirX * PROJECTILE_SPAWN_FORWARD,
							                            transform->position.y + PROJECTILE_SPAWN_HEIGHT,
							                            pz + castDirZ * PROJECTILE_SPAWN_FORWARD),
							          castYaw);

							switch (def.shape) {
							case MagicShape::Projectile:
								{
									const aq::math::Vector3 spawn(px + castDirX * PROJECTILE_SPAWN_FORWARD,
									                              transform->position.y + PROJECTILE_SPAWN_HEIGHT,
									                              pz + castDirZ * PROJECTILE_SPAWN_FORWARD);
									RequestProjectile(def, magicIndex, attribute, color, stats->magic, spawn, castYaw);
								}
								break;
							case MagicShape::Cone:
								{
									intent->shape    = AttackShape::Fan;
									intent->centerX  = px;
									intent->centerZ  = pz;
									intent->yaw      = castYaw;
									intent->radius   = def.range;
									intent->angleDeg = def.angle;
									intentUsed       = true;

									// 正面の射程内に壁があれば、演出が届くころに痕を残す(07 §11)。
									const rules::GridRayHit wall = rules::RaycastGrid(GetBlockingGridMap(*session), px, pz,
									                                                  castDirX, castDirZ, def.range);
									RequestWallMark(def, wall, transform->position.y + PROJECTILE_SPAWN_HEIGHT, def.mark.delay * wall.distance / def.range);

									// 極大魔法は、扇の中の壁一面に残す(14 §5.1)。
									if (def.level >= CAST_ROOTED_LEVEL) {
										for (int32_t i = 0; i < GRAND_MARK_COUNT; ++i) {
											const float rate = 2.0f * static_cast<float>(i) / static_cast<float>(GRAND_MARK_COUNT - 1) - 1.0f;
											const float yaw  = castYaw + rate * def.angle * 0.45f * DEG_TO_RAD;
											const rules::GridRayHit side = rules::RaycastGrid(GetBlockingGridMap(*session), px, pz, std::sin(yaw), std::cos(yaw), def.range);
											const float height = PROJECTILE_SPAWN_HEIGHT + ((i % 2 == 0) ? 0.2f : 1.5f);
											RequestWallMark(def, side, transform->position.y + height, 0.1f + 0.35f * side.distance / def.range);
										}
									}

									// 演出: fx.area があればそのパーティクル(扇の根元から前方へ)。なければ前方の長方形
									// (長さ = 半径、幅 = 扇の端の開き。半円より広い扇は直径まで)。
									const float halfAngle = std::fmin(def.angle, 180.0f) * 0.5f * DEG_TO_RAD;
									const float width     = 2.0f * def.range * std::sin(halfAngle);
									if (RequestFx(def.fx.area, FxKind::Area, def.id.c_str(),
									             aq::math::Vector3(px, transform->position.y + MAGIC_EFFECT_HEIGHT, pz), castYaw)) {
										break;
									}
									RequestAreaBox(aq::math::Vector3(px + castDirX * def.range * 0.5f, MAGIC_EFFECT_HEIGHT,
									               pz + castDirZ * def.range * 0.5f),
									               aq::math::Vector3(width, MAGIC_EFFECT_THICKNESS, def.range),
									               castYaw, color);
								}
								break;
							case MagicShape::Beam:
								{
									// 壁か閉じた扉までの長さにする(14 §3.2)
									const rules::GridRayHit wall   = rules::RaycastGrid(GetBlockingGridMap(*session), px, pz, castDirX, castDirZ, def.range);
									const float             length = wall.hit ? wall.distance : def.range;
									intent->shape    = AttackShape::Beam;
									intent->centerX  = px;
									intent->centerZ  = pz;
									intent->yaw      = castYaw;
									intent->radius   = length;
									intent->angleDeg = 0.0f;
									intent->width    = def.width;
									intentUsed       = true;
									RequestWallMark(def, wall, transform->position.y + PROJECTILE_SPAWN_HEIGHT, 0.0f);

									// 光線の先(壁なら、その手前)の演出(14 §5.1)。
									const float end = std::fmax(0.0f, length - BEAM_HIT_GAP);
									RequestFx(def.fx.hit, FxKind::Hit, def.id.c_str(),
									          aq::math::Vector3(px + castDirX * end, transform->position.y + PROJECTILE_SPAWN_HEIGHT, pz + castDirZ * end), castYaw);

									if (RequestFx(def.fx.area, FxKind::Area, def.id.c_str(),
									              aq::math::Vector3(px, transform->position.y + MAGIC_EFFECT_HEIGHT, pz), castYaw)) {
										break;
									}
									RequestAreaBox(aq::math::Vector3(px + castDirX * length * 0.5f, MAGIC_EFFECT_HEIGHT, pz + castDirZ * length * 0.5f),
									               aq::math::Vector3(def.width, MAGIC_EFFECT_THICKNESS, length), castYaw, color);
								}
								break;
							case MagicShape::Nova:
								{
									intent->shape    = AttackShape::Circle;
									intent->centerX  = px;
									intent->centerZ  = pz;
									intent->yaw      = castYaw;
									intent->radius   = def.range;
									intent->angleDeg = 0.0f;
									intentUsed       = true;

									// 演出: fx.area があればそのパーティクル。なければ主人公中心の平たい大きな箱(1 辺 = 直径)。
									if (RequestFx(def.fx.area, FxKind::Area, def.id.c_str(),
									             aq::math::Vector3(px, transform->position.y + MAGIC_EFFECT_HEIGHT, pz), castYaw)) {
										break;
									}
									RequestAreaBox(aq::math::Vector3(px, MAGIC_EFFECT_HEIGHT, pz),
									               aq::math::Vector3(def.range * 2.0f, MAGIC_EFFECT_THICKNESS, def.range * 2.0f),
									               castYaw, color);
								}
								break;
							default:
								break;
							}

							{
								const float length = (def.shape == MagicShape::Beam) ? intent->radius : 0.0f;
								RequestScatter(def.fx.scatter, px, pz, castYaw, length);
							}

							if (intentUsed) {
								intent->owner      = AttackOwner::Player;
								intent->attack     = stats->magic;
								intent->magicIndex = magicIndex;
								intent->magicPower = def.power;
								intent->attribute  = attribute;
								intent->serial     = NextSerial(intent->serial);
							}

							if (def.castTime <= 0.0f) { RequestActionAnim(*player, PLAYER_ANIM_CAST, CAST_ANIM_SEC); }   // 詠唱のアニメは、放った後まで 1 本で続く

							// 自動確認用。書式は固定(05)。スロットは人間向けの番号。
							aq::StartupMarkf("[md] cast: magic=%s shape=%s slot=%d mp=%d",
							                 def.id.c_str(), GetShapeName(def.shape), slot + 1, stats->mp);
						};

						// 唱えている間(14 §3.1)。時間が来たら放つ。このフレームは、ほかの魔法も物理攻撃も出さない。
						if (castDef != nullptr) {
							cast->elapsed += dt;
							if (cast->elapsed + CAST_TIME_EPSILON < cast->duration) { return; }

							const int32_t magicIndex = cast->magicIndex;
							const int32_t ownedIndex = rules::FindOwned(inventory, magicIndex);
							if (ownedIndex < 0 || stats->mp < static_cast<int32_t>(std::lround(castDef->mpCost))) {
								CancelCast(*cast, "Lost", stats->mp);   // 普通は起きない(デバッグで魔法を外したとき)
								return;
							}
							cast->magicIndex    = -1;
							cast->releasedIndex = magicIndex;
							cast->releasedTime  = 0.0f;
							releaseMagic(*castDef, magicIndex, ownedIndex, cast->slot);
							return;
						}

						const bool castBuffered = !playerInput->castTriggered && dodge->castBuffer > 0.0f;
						if ((playerInput->castTriggered || castBuffered) && magicTable != nullptr) {
							const int32_t slot       = inventory.selectedSlot;
							const int32_t magicIndex = (slot >= 0 && slot < rules::MAGIC_SLOT_COUNT) ? inventory.slots[slot] : -1;
							const int32_t ownedIndex = rules::FindOwned(inventory, magicIndex);

							if (magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable->magics.size()) || ownedIndex < 0) {
								// 空のスロット(04 §2 の文言)。
								dodge->castBuffer = 0.0f;
								aq::StartupMark("[md] cast failed: reason=NoMagic");
								notification->Push("魔法がありません", NotificationKind::CastFailed);
							} else {
								const MagicDef& def    = magicTable->magics[static_cast<uint32_t>(magicIndex)];
								const int32_t   mpCost = static_cast<int32_t>(std::lround(def.mpCost));

								if (stats->mp < mpCost) {
									dodge->castBuffer = 0.0f;
									aq::StartupMark("[md] cast failed: reason=NoMp");
									notification->Push("MP が足りません", NotificationKind::CastFailed);
								} else if (inventory.cooldown[ownedIndex] > 0.0f) {
									// 再使用待ちの間は何もしない(通知なし。ログだけ)。回避のあとの先行入力なら、明けるまで待つ。
									if (!castBuffered) { aq::StartupMark("[md] cast failed: reason=Cooldown"); }
								} else {
									dodge->castBuffer = 0.0f;
									// 撃てる。詠唱のある魔法は唱え始め、無い魔法はその場で放つ(14 §3.1)。
									if (def.castTime > 0.0f) {
										cast->magicIndex = magicIndex;
										cast->slot       = slot;
										cast->elapsed    = 0.0f;
										cast->duration   = def.castTime;
										if (def.level >= CAST_ROOTED_LEVEL) {
											RequestActionAnim(*player, PLAYER_ANIM_CAST_GRAND, CAST_GRAND_ANIM_SEC);
										} else {
											RequestActionAnim(*player, PLAYER_ANIM_CAST_MID, CAST_MID_ANIM_SEC);
										}
										RequestFx(def.fx.charge, FxKind::Charge, def.id.c_str(), aq::math::Vector3(transform->position.x, transform->position.y, transform->position.z),
										          mover->yaw, entity.GetHandle(), false, true, true);

										// 自動確認用。書式は固定(14 §6.0)。
										aq::StartupMarkf("[md] cast: begin magic=%s time=%.2f", def.id.c_str(), static_cast<double>(def.castTime));
										return;
									}
									releaseMagic(def, magicIndex, ownedIndex, slot);
								}
							}
						}

						// 物理攻撃(01 §2.1)。押した瞬間に、主人公が向いている方へ扇を出す(移動中は移動の向き、止まっていれば最後に向いていた向き。
						// 魔法と同じく、カメラの前方へは向き直らない。09 §12.2 段4-3)。
						const bool attackWanted = playerInput->attackTriggered || dodge->attackBuffer > 0.0f;
						if (intentUsed || !attackWanted || stats->meleeCooldown > 0.0f) { return; }
						dodge->attackBuffer = 0.0f;

						const float attackYaw = mover->yaw;

						intent->shape      = AttackShape::Fan;
						intent->owner      = AttackOwner::Player;
						intent->centerX    = transform->position.x;
						intent->centerZ    = transform->position.z;
						intent->yaw        = attackYaw;
						intent->radius     = melee.range;
						intent->angleDeg   = melee.angle;
						intent->attack     = stats->attack;
						intent->magicIndex = -1;
						intent->magicPower = 0.0f;
						intent->attribute  = Attribute::None;   // 物理は無属性の攻撃(01 §2.1)
						intent->serial     = NextSerial(intent->serial);

						stats->meleeCooldown = melee.cooldown;
						RequestActionAnim(*player, PLAYER_ANIM_ATTACK, ATTACK_ANIM_SEC);

						// 振りの演出(08 A4)。扇(range / angle)の端をなぞる弧で、置き方は Cone の魔法の area と同じ(足元・主人公の向き)。
						// 再使用待ちの間は上で抜けるので出ない。fx が無ければ何も出さない。
						RequestFx(melee.fx.swing, FxKind::MeleeSwing, "Melee",
						          aq::math::Vector3(transform->position.x, transform->position.y + MAGIC_EFFECT_HEIGHT, transform->position.z), attackYaw);
					});
			}
		}
	}
}
