#include "stdafx.h"
#include "EnemyAISystem.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include "ECS/MagicFxHelper.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Combat.h"
#include "Rules/GridCollision.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 追跡をやめて待機へ戻る距離(感知半径に掛ける。01 §2.3) */
				static constexpr float LOSE_SIGHT_RATE = 1.5f;

				/** 初期位置に着いたとみなす距離 [m] */
				static constexpr float HOME_ARRIVE_DISTANCE = 0.05f;

				/** ひるみで後ろへ押される距離 [m](ひるみの間に均等に動く。01 §2.4「少し後ろへ押される」) */
				static constexpr float STAGGER_KNOCKBACK_DISTANCE = 0.6f;

				/** 予備動作の点滅の周期 [秒](前半は点滅の色、後半は元の色) */
				static constexpr float WINDUP_FLASH_PERIOD = 0.12f;

				/** 被弾の潰れと光の長さ [秒](CombatSystem の ENEMY_HIT_REACT_TIME と同じ値。08 §2.3) */
				static constexpr float ENEMY_HIT_REACT_TIME = 0.12f;

				/** 被弾の潰れの大きさ(横は 1 + この値 × t、縦は 1 - この値 × t 倍。t は 1 → 0) */
				static constexpr float HIT_SQUASH_WIDE   = 0.15f;
				static constexpr float HIT_SQUASH_NARROW = 0.20f;

				/** 歩きと判定する水平速度の大きさ [m/秒](これより速いと歩き。08 §2.4) */
				static constexpr float WALK_SPEED_THRESHOLD = 0.1f;

				/** 歩きの上下の周期 [秒] と、縦の振れ幅(縦は 1 + この値 × sin) */
				static constexpr float WALK_BOB_PERIOD    = 0.3f;
				static constexpr float WALK_BOB_AMPLITUDE = 0.08f;

				/** 予備動作の溜め(p は 0 → 1)。縦は 1 - この値 × p、横は 1 + この値 × p 倍 */
				static constexpr float WINDUP_CROUCH_NARROW = 0.25f;
				static constexpr float WINDUP_CROUCH_WIDE   = 0.10f;

				/** 攻撃の伸びの長さ [秒] */
				static constexpr float ENEMY_FLOURISH_TIME = 0.1f;

				/** 攻撃の伸びの大きさ(q は 1 → 0)。縦は 1 + この値 × q、横は 1 - この値 × q 倍 */
				static constexpr float FLOURISH_TALL   = 0.15f;
				static constexpr float FLOURISH_THIN   = 0.05f;

				/** 被弾の明るい色。属性が Light のときは白と区別できないので金色にする */
				static const aq::math::Vector4 ENEMY_HIT_COLOR       = { 1.0f, 1.0f, 1.0f, 1.0f };
				static const aq::math::Vector4 ENEMY_GUARD_COLOR     = { 0.45f, 0.6f, 1.0f, 1.0f };
				static const aq::math::Vector4 ENEMY_FROZEN_COLOR    = { 0.35f, 0.70f, 1.0f, 1.0f };
				static const aq::math::Vector4 ENEMY_HIT_COLOR_LIGHT = { 1.0f, 0.85f, 0.4f, 1.0f };

				/**
				 * モデルの敵の色の重ねの強さ(SkeletalMesh::SetTintColor の a。G-Buffer の色 = lerp(テクスチャの色, 色, a)。09 §14.3)。
				 * ふだんは属性の表示色を薄く重ね(属性 None は重ねずテクスチャの色のまま)、被弾・無効・点滅・撃破は今の箱と同じ色で見分けられる強さ
				 */
				static constexpr float ENEMY_TINT_BASE_ALPHA   = 0.25f;
				static constexpr float ENEMY_TINT_HIT_ALPHA    = 0.75f;
				static constexpr float ENEMY_TINT_GUARD_ALPHA  = 0.6f;
				static constexpr float ENEMY_TINT_FLASH_ALPHA  = 0.5f;
				static constexpr float ENEMY_TINT_FROZEN_ALPHA = 0.6f;
				static constexpr float ENEMY_TINT_DEFEAT_ALPHA = 0.75f;


				/** 次の攻撃を選んで enemy に書く。評価用の環境変数 MD_DEBUG_ENEMY_ATTACK の id を持つ敵は、いつもそれを選ぶ */
				void PickNextAttack(EnemyComponent& enemy, const EnemyDef& def)
				{
					static const std::string DEBUG_ATTACK = []()
						{
							const char* const value = std::getenv("MD_DEBUG_ENEMY_ATTACK");
							return std::string(value != nullptr ? value : "");
						}();

					// xorshift32。上位 24 bit を [0, 1) にする
					uint32_t& random = enemy.randomState;
					random ^= random << 13;
					random ^= random >> 17;
					random ^= random << 5;
					const float random01 = static_cast<float>(random >> 8) / 16777216.0f;

					const int32_t count = static_cast<int32_t>(def.attacks.size());
					float         weights[MAX_ENEMY_ATTACK_COUNT] = {};
					for (int32_t i = 0; i < count; ++i) { weights[i] = def.attacks[i].weight; }

					const int32_t last   = (enemy.attackRepeat > 0) ? enemy.nextAttackIndex : -1;
					int32_t       picked = rules::PickAttack(weights, count, last, enemy.attackRepeat, random01);
					if (!DEBUG_ATTACK.empty()) {
						for (int32_t i = 0; i < count; ++i) {
							if (def.attacks[i].id == DEBUG_ATTACK) { picked = i; }
						}
					}

					// 回数は 2 で除かれるので、数え過ぎないところで止める
					static constexpr uint8_t REPEAT_COUNT_MAX = 100;
					if (picked != last) {
						enemy.attackRepeat = 1;
					} else if (enemy.attackRepeat < REPEAT_COUNT_MAX) {
						++enemy.attackRepeat;
					}
					enemy.nextAttackIndex = static_cast<uint8_t>(picked);
				}


				/** プレイヤーの今の位置と当たり半径 */
				struct PlayerTarget
				{
					bool  valid  = false;
					float x      = 0.0f;
					float z      = 0.0f;
					float radius = 0.0f;
				};


				/**
				 * (fromX, fromZ) から (toX, toZ) へ speed で向かう速度を mover に書き、向きを進む方向にする。
				 * 残りの距離が 1 フレームで進む量より短ければ、行き過ぎないよう速度を落とす。
				 */
				void MoveToward(MoverComponent* mover, const float fromX, const float fromZ,
				                const float toX, const float toZ, const float speed, const float dt)
				{
					const float dx       = toX - fromX;
					const float dz       = toZ - fromZ;
					const float distance = std::sqrt(dx * dx + dz * dz);
					if (distance <= 0.0f) {
						mover->velocity = aq::math::Vector3::Zero;
						return;
					}

					const float actualSpeed = (dt > 0.0f) ? std::fmin(speed, distance / dt) : speed;
					mover->velocity.Set(dx / distance * actualSpeed, 0.0f, dz / distance * actualSpeed);
					mover->yaw = std::atan2(dx, dz);
				}

				/**
				 * 倒れた敵(Defeated)の縮みと破棄(08 §2.4)。defeatTimer を減らし、見た目を基準の大きさ × t 倍にして明るい色にする
				 * (基準は箱なら def.scale、モデルなら 1。09 §14.3)。0 になったら破棄を 1 回だけ積む。敵表が引けなくても破棄は積む。
				 */
				void UpdateDefeated(const DungeonSessionComponent* session)
				{
					auto&       context = aq::ecs::EntityContext::Get();
					const float dt      = aq::Engine::GetDeltaTime();

					const AttributeTable* attributeTable = (session != nullptr) ? session->attributeTable.get() : nullptr;

					aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
						[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
						{
							if (enemy->state != EnemyState::Defeated) { return; }

							mover->velocity    = aq::math::Vector3::Zero;
							enemy->defeatTimer = std::fmax(0.0f, enemy->defeatTimer - dt);

							const EnemyDef* def = nullptr;
							if (session != nullptr && session->enemyTable
							 && enemy->defIndex >= 0 && enemy->defIndex < static_cast<int32_t>(session->enemyTable->enemies.size())) {
								def = &session->enemyTable->enemies[static_cast<uint32_t>(enemy->defIndex)];
							}

							if (def != nullptr) {
								// 縮み(t は 1 → 0)。箱の足元が地面に着くよう y は scale の半分。モデルは底が原点なので y は 0 のまま。
								const bool  isModel = entity.GetComponent<aq::ecs::SkeletalMeshComponent>() != nullptr;
								const float t       = std::fmin(1.0f, enemy->defeatTimer / ENEMY_DEFEAT_TIME);
								const float scale   = (isModel ? 1.0f : def->scale) * t;
								transform->scale.Set(scale, scale, scale);
								transform->position.y = isModel ? 0.0f : scale * 0.5f;

								if (enemy->colorState != EnemyColorState::Defeat) {
									ApplyEnemyColor(entity, EnemyColorState::Defeat, enemy->attribute, attributeTable, def->model.tint);
									enemy->colorState = EnemyColorState::Defeat;
								}
							}

							if (enemy->defeatTimer <= 0.0f && !enemy->removeRequested) {
								enemy->removeRequested = true;
								context.RequestDestroyEntity(entity.GetHandle());
								if (def != nullptr) {
									aq::StartupMarkf("[md] enemy: removed %s#%d", def->id.c_str(), enemy->enemyIndex);
								}
							}
						});
				}


				/**
				 * 敵の見た目を進める(08 §2.4)。判定(Mover::radius・攻撃の円)は変えず、見た目の scale と位置・色だけを書く。
				 * 止まっている敵(frozen)は体の動き(歩き・攻撃の伸び)を進めず、当てた反応(光・潰れ)だけを進める(12 §2.3)。予備動作の点滅も消す
				 */
				void UpdateEnemyLook(const aq::ecs::Entity& entity, EnemyComponent& enemy, const MoverComponent& mover, aq::ecs::TransformComponent& transform,
				                     const EnemyDef& def, const AttributeTable* attributeTable, const float dt, const bool frozen)
				{
					const float bodyDt = frozen ? 0.0f : dt;

					// モデルの敵(09 §14.3)は跳ねる・溜める・体当たりをアニメが出すので、歩き・溜め・攻撃の伸びはかけず、
					// 被弾の潰れだけを 1 倍の大きさにかける。
					const bool isModel = entity.GetComponent<aq::ecs::SkeletalMeshComponent>() != nullptr;
					enemy.hitTimer      = std::fmax(0.0f, enemy.hitTimer - dt);
					enemy.flourishTimer = std::fmax(0.0f, enemy.flourishTimer - bodyDt);
					enemy.justFreezeTimer = std::fmax(0.0f, enemy.justFreezeTimer - dt);

					// 歩き。動いている間だけ経過時間を進め、止まったら 0 へ戻す(縦は 1)。
					const float speedXZ = std::sqrt(mover.velocity.x * mover.velocity.x + mover.velocity.z * mover.velocity.z);
					float       tall    = 1.0f;
					float       thin    = 1.0f;
					if (speedXZ > WALK_SPEED_THRESHOLD) {
						enemy.walkTimer += bodyDt;
						tall *= 1.0f + WALK_BOB_AMPLITUDE * std::sin(2.0f * 3.14159265f * enemy.walkTimer / WALK_BOB_PERIOD);
					} else {
						enemy.walkTimer = 0.0f;
					}

					// 予備動作の溜め(p は 0 → 1)。しゃがんで横へ広がる。
					if (enemy.state == EnemyState::Windup) {
						const float windup = def.attacks[enemy.attackIndex].windup;
						const float p      = (windup > 0.0f) ? std::fmin(1.0f, std::fmax(0.0f, 1.0f - enemy.stateTimer / windup)) : 1.0f;
						tall *= 1.0f - WINDUP_CROUCH_NARROW * p;
						thin *= 1.0f + WINDUP_CROUCH_WIDE * p;
					}

					// 攻撃の伸び(q は 1 → 0)。縦へ伸びて横が細くなる。
					if (enemy.flourishTimer > 0.0f) {
						const float q = std::fmin(1.0f, enemy.flourishTimer / ENEMY_FLOURISH_TIME);
						tall *= 1.0f + FLOURISH_TALL * q;
						thin *= 1.0f - FLOURISH_THIN * q;
					}

					// 被弾の潰れ(t は 1 → 0)。横に広がり縦に縮む。箱の足元が地面に着くよう y は scale.y の半分。
					// モデルは底が原点なので y は 0 のまま。無効のときは潰さず、青灰色に光るだけ(通ったときの白い光と見分ける)
					const float hitRate = enemy.hitGuarded ? 0.0f : std::fmin(1.0f, enemy.hitTimer / ENEMY_HIT_REACT_TIME);
					const float wide    = 1.0f + HIT_SQUASH_WIDE * hitRate;
					const float narrow  = 1.0f - HIT_SQUASH_NARROW * hitRate;
					if (isModel) {
						transform.scale.Set(wide, narrow, wide);
						transform.position.y = 0.0f;
					} else {
						transform.scale.Set(def.scale * wide * thin, def.scale * narrow * tall, def.scale * wide * thin);
						transform.position.y = transform.scale.y * 0.5f;
					}

					// 色の優先順位は 被弾 > ジャスト回避で止まっている青 > 予備動作の点滅 > 属性色(撃破は先頭で return 済みで、UpdateDefeated が書く)。変わるときだけ書く。
					EnemyColorState colorState = EnemyColorState::Base;
					if (enemy.hitTimer > 0.0f) {
						colorState = enemy.hitGuarded ? EnemyColorState::Guard : EnemyColorState::Hit;
					} else if (enemy.justFreezeTimer > 0.0f) {
						colorState = EnemyColorState::Frozen;
					} else if (!frozen && enemy.state == EnemyState::Windup
					        && std::fmod(enemy.stateTimer, WINDUP_FLASH_PERIOD) >= WINDUP_FLASH_PERIOD * 0.5f) {
						colorState = EnemyColorState::Flash;
					}
					if (colorState != enemy.colorState) {
						ApplyEnemyColor(entity, colorState, enemy.attribute, attributeTable, def.model.tint);
						enemy.colorState = colorState;
					}
				}
			}


			void ApplyEnemyColor(const aq::ecs::Entity& entity, const EnemyColorState colorState, const Attribute attribute,
			                     const AttributeTable* attributeTable, const float baseTint)
			{
				aq::math::Vector4 color;
				float             tintAlpha = 0.0f;
				switch (colorState) {
				case EnemyColorState::Hit:
					color     = (attribute == Attribute::Light) ? ENEMY_HIT_COLOR_LIGHT : ENEMY_HIT_COLOR;
					tintAlpha = ENEMY_TINT_HIT_ALPHA;
					break;
				case EnemyColorState::Guard:
					color     = ENEMY_GUARD_COLOR;
					tintAlpha = ENEMY_TINT_GUARD_ALPHA;
					break;
				case EnemyColorState::Flash:
					color     = ENEMY_FLASH_COLOR;
					tintAlpha = ENEMY_TINT_FLASH_ALPHA;
					break;
				case EnemyColorState::Frozen:
					color     = ENEMY_FROZEN_COLOR;
					tintAlpha = ENEMY_TINT_FROZEN_ALPHA;
					break;
				case EnemyColorState::Defeat:
					color     = (attribute == Attribute::Light) ? ENEMY_HIT_COLOR_LIGHT : ENEMY_HIT_COLOR;
					tintAlpha = ENEMY_TINT_DEFEAT_ALPHA;
					break;
				case EnemyColorState::Base:
				default:
					// 属性 None はテクスチャの色のまま(重ねない)。箱は今までどおり属性の表示色で塗る
					color     = GetAttributeColor(attributeTable, attribute);
					tintAlpha = (attribute == Attribute::None) ? 0.0f : ENEMY_TINT_BASE_ALPHA;
					if (baseTint >= 0.0f) { tintAlpha = baseTint; }   // 敵ごとの指定(属性の色がテクスチャに入っている敵は 0。09 §15.2)
					break;
				}

				if (auto* boxMesh = entity.GetComponent<aq::ecs::BoxStaticMeshComponent>()) {
					boxMesh->SetColor(color);
					return;
				}
				if (auto* skeletalMesh = entity.GetComponent<aq::ecs::SkeletalMeshComponent>()) {
					skeletalMesh->GetSkeletalMesh()->SetTintColor(aq::math::Vector4(color.x, color.y, color.z, tintAlpha));
				}
			}


			void InitializeEnemyAttack(EnemyComponent& enemy, const EnemyDef& def, const uint32_t seed)
			{
				enemy.randomState  = (seed != 0) ? seed : 1;
				enemy.attackRepeat = 0;
				PickNextAttack(enemy, def);
				enemy.attackIndex = enemy.nextAttackIndex;
			}


			void EnemyAISystem::Update()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();

				// 撃破の縮みと破棄は、結果が出たあとも進める(結果画面の後ろに縮みかけの敵を残さない)。
				// 止めるのは魔法メニュー中(一時停止で、結果がまだ出ていない)だけ(EffectSystem と同じ。08 §2.4)。
				// 結果画面の一時停止の間も仕事があるので、この System は GetGroupBits を持たない(06 §3)。
				if (!IsMenuPaused()) {
					UpdateDefeated(session);
				}

				if (!IsGameplayActive()) { return; }
				if (session == nullptr || !session->enemyTable) { return; }

				const EnemyTable&     enemyTable     = *session->enemyTable;
				const AttributeTable* attributeTable = session->attributeTable.get();
				const float           dt             = aq::Engine::GetDeltaTime();

				// 壁や閉じた扉の向こうのプレイヤーには気づかない(14 §4)。
				const rules::GridMap grid = GetBlockingGridMap(*session);

				// プレイヤー(前のフレームの MovementSystem が動かした位置)。
				PlayerTarget player;
				if (context.IsValid(session->playerHandle)) {
					const auto* transform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
					const auto* mover     = context.GetComponent<MoverComponent>(session->playerHandle);
					if (transform != nullptr && mover != nullptr) {
						player.valid  = true;
						player.x      = transform->position.x;
						player.z      = transform->position.z;
						player.radius = mover->radius;
					}
				}

				// 止まっている敵は考えない・攻撃しない(06 §4)
				aq::ecs::ForeachActive<EnemyComponent, MoverComponent, AttackIntentComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, AttackIntentComponent* intent,
					    aq::ecs::TransformComponent* transform)
					{
						// 倒れた敵の縮みと破棄は UpdateDefeated が進める(結果が出たあとも動かすため、ここでは何もしない)。
						if (enemy->state == EnemyState::Defeated) {
							mover->velocity = aq::math::Vector3::Zero;
							return;
						}
						if (enemy->defIndex < 0 || enemy->defIndex >= static_cast<int32_t>(enemyTable.enemies.size())) { return; }
						const EnemyDef& def = enemyTable.enemies[static_cast<uint32_t>(enemy->defIndex)];

						const float x = transform->position.x;
						const float z = transform->position.z;

						float distanceToPlayer = 0.0f;
						if (player.valid) {
							const float dx = player.x - x;
							const float dz = player.z - z;
							distanceToPlayer = std::sqrt(dx * dx + dz * dz);
						}

						enemy->attackCooldown = std::fmax(0.0f, enemy->attackCooldown - dt);
						enemy->stateTimer     = std::fmax(0.0f, enemy->stateTimer - dt);

						switch (enemy->state) {
						case EnemyState::Idle:
							// 感知半径に入り、間に壁が無ければ追跡。入っていなければ初期位置へ戻る。
							if (player.valid && distanceToPlayer <= def.sightRange && rules::IsLineClear(grid, x, z, player.x, player.z)) {
								enemy->state = EnemyState::Chase;
								break;
							}
							{
								const float hx = enemy->homeX - x;
								const float hz = enemy->homeZ - z;
								if (std::sqrt(hx * hx + hz * hz) > HOME_ARRIVE_DISTANCE) {
									MoveToward(mover, x, z, enemy->homeX, enemy->homeZ, def.moveSpeed, dt);
								} else {
									mover->velocity = aq::math::Vector3::Zero;
								}
							}
							break;

						case EnemyState::Attack:
							// 当たりは予備動作の終わりに出した。recovery の間は動かず・向きも変えず、終わったら追跡へ戻る(09 §15.2)。
							if (enemy->stateTimer > 0.0f) {
								mover->velocity = aq::math::Vector3::Zero;
								break;
							}
							enemy->state = EnemyState::Chase;
							[[fallthrough]];

						case EnemyState::Chase:
							if (!player.valid || distanceToPlayer > def.sightRange * LOSE_SIGHT_RATE) {
								enemy->state    = EnemyState::Idle;
								mover->velocity = aq::math::Vector3::Zero;
								break;
							}
							// 次の攻撃がプレイヤーに届けば予備動作へ(扇も、ここで相手を向くので距離だけを見る)。
							if (enemy->attackCooldown <= 0.0f
							 && rules::IsCircleOverlap(x, z, def.attacks[enemy->nextAttackIndex].range, player.x, player.z, player.radius)) {
								enemy->attackIndex = enemy->nextAttackIndex;
								PickNextAttack(*enemy, def);
								const EnemyAttackDef& attack = def.attacks[enemy->attackIndex];

								enemy->state      = EnemyState::Windup;
								enemy->stateTimer = attack.windup;
								mover->velocity   = aq::math::Vector3::Zero;
								mover->yaw        = std::atan2(player.x - x, player.z - z);
								if (def.attacks.size() > 1) {
									aq::StartupMarkf("[md] enemy-attack: %s#%d %s next=%s", def.id.c_str(), enemy->enemyIndex,
									                 attack.id.c_str(), def.attacks[enemy->nextAttackIndex].id.c_str());
								}
								// 予備動作の足元の演出。持ち主(この敵)が予備動作でなくなったら EffectSystem が消す(08 §2.4)。
								RequestFx(attack.fxWindup, FxKind::EnemyWindup, def.id.c_str(), aq::math::Vector3(x, 0.05f, z), 0.0f,
								          entity.GetHandle(), true);
								// 攻撃が届く範囲の予測(円か扇。地面のデカール。粒の輪の有無に関係なく常に出す。08 §2.5)。
								if (attack.windup > 0.0f) {
									char telegraphLabel[32] = {};
									std::snprintf(telegraphLabel, sizeof(telegraphLabel), "%s#%d", def.id.c_str(), enemy->enemyIndex);
									RequestTelegraph(aq::math::Vector3(x, 0.0f, z), mover->yaw, attack.range + player.radius, attack.angle,
									                 attack.windup, entity.GetHandle(), telegraphLabel);
								}
								break;
							}
							// プレイヤーへ直線で近づく(経路探索はしない)。体が触れるところで止まる。
							if (distanceToPlayer > def.radius + player.radius) {
								MoveToward(mover, x, z, player.x, player.z, def.moveSpeed, dt);
							} else {
								mover->velocity = aq::math::Vector3::Zero;
								mover->yaw      = std::atan2(player.x - x, player.z - z);
							}
							break;

						case EnemyState::Windup:
						{
							// 予備動作の間は止まる。終わったら自分の AttackIntent に円か扇を書く(同じフレームの CombatSystem が判定する)。
							mover->velocity = aq::math::Vector3::Zero;
							if (enemy->stateTimer > 0.0f) { break; }

							const EnemyAttackDef& attack = def.attacks[enemy->attackIndex];
							intent->shape    = attack.IsFan() ? AttackShape::Fan : AttackShape::Circle;
							intent->owner    = AttackOwner::Enemy;
							intent->centerX  = x;
							intent->centerZ  = z;
							intent->yaw      = mover->yaw;
							intent->radius   = attack.range;
							intent->angleDeg = attack.angle;
							intent->attack   = def.attack * attack.power;
							intent->serial   = (intent->serial == UINT32_MAX) ? 1 : intent->serial + 1;

							enemy->state          = EnemyState::Attack;
							enemy->stateTimer     = attack.recovery;
							enemy->attackCooldown = def.attackCooldown;
							enemy->flourishTimer  = ENEMY_FLOURISH_TIME;
							break;
						}

						case EnemyState::Stagger:
							// ひるみ中は自分では動かず、少し後ろへ押される(01 §2.4)。
							if (enemy->stateTimer <= 0.0f) {
								enemy->state    = EnemyState::Chase;
								mover->velocity = aq::math::Vector3::Zero;
								break;
							}
							{
								const float knockSpeed = (def.staggerTime > 0.0f) ? STAGGER_KNOCKBACK_DISTANCE / def.staggerTime : 0.0f;
								mover->velocity.Set(enemy->knockbackX * knockSpeed, 0.0f, enemy->knockbackZ * knockSpeed);
							}
							break;

						case EnemyState::Defeated:
						default:
							break;
						}

						UpdateEnemyLook(entity, *enemy, *mover, *transform, def, attributeTable, dt, false);
					});

				// 止まっている敵も、当てた反応はその場で出す(12 §2.3)。
				aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
					{
						if (enemy->state == EnemyState::Defeated || !context.IsFrozen(entity.GetHandle())) { return; }
						if (enemy->defIndex < 0 || enemy->defIndex >= static_cast<int32_t>(enemyTable.enemies.size())) { return; }
						UpdateEnemyLook(entity, *enemy, *mover, *transform, enemyTable.enemies[static_cast<uint32_t>(enemy->defIndex)], attributeTable, dt, true);
					});
			}
		}
	}
}
