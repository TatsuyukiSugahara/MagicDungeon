#include "stdafx.h"
#include "CombatSystem.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include "ECS/MagicFxHelper.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Attribute.h"
#include "Rules/Combat.h"
#include "Rules/GridCollision.h"
#include "Rules/Dodge.h"
#include "Rules/Growth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/**
				 * デバッグ用の無敵(環境変数 MD_DEBUG_INVINCIBLE が設定されていれば有効)。敵の攻撃が当たっても主人公の HP を減らさない。
				 * 撮影での評価や見た目の確認で、主人公がやられてゲームオーバーの画面になるのを防ぐ。最初に読んだときにログを 1 行出す
				 */
				bool IsDebugInvincible()
				{
					static const bool invincible = []()
						{
							const bool enabled = std::getenv("MD_DEBUG_INVINCIBLE") != nullptr;
							if (enabled) { aq::StartupMark("[md] debug: invincible=1"); }
							return enabled;
						}();
					return invincible;
				}


				/** 頭上の文字を出す高さ(敵の見た目の大きさの上にこれだけ足す)[m] */
				static constexpr float FLOATING_TEXT_HEAD_MARGIN = 0.3f;

				/** 無効(相性が合わない)のときの光の長さ [秒]。通ったときより長く、青灰色に光らせて見分けやすくする */
				constexpr float ENEMY_GUARD_REACT_TIME = 0.3f;

				/** 被弾の潰れと光の長さ [秒](08 §2.3。EnemyComponent::hitTimer に立てる) */
				static constexpr float ENEMY_HIT_REACT_TIME = 0.12f;

				/** ログの by= に出す物理攻撃の名前(書式は固定。05) */
				static const char* HIT_BY_MELEE = "Melee";

				/** 相性が合わずダメージが 0 のときに頭上へ出す文字と色(01 §2.4・04 §2。数値は白、「無効」は灰) */
				static const char*             FLOATING_TEXT_IMMUNE       = "無効";
				static const aq::math::Vector4 FLOATING_TEXT_DAMAGE_COLOR = { 1.0f, 1.0f, 1.0f, 1.0f };
				static const aq::math::Vector4 FLOATING_TEXT_IMMUNE_COLOR = { 0.6f, 0.6f, 0.6f, 1.0f };

				/** ヒットストップの時間 [秒](03 §3.1 が一次資料。06 §5) */
				static constexpr float HITSTOP_HIT  = 0.05f;  // プレイヤーの攻撃がダメージを通した(プレイヤーと敵。弾は敵だけ)
				static constexpr float HITSTOP_KILL = 0.09f;  // とどめで敵が倒れた(プレイヤーだけ)
				static constexpr float HITSTOP_HURT = 0.08f;  // 敵の攻撃がプレイヤーに当たった(プレイヤーと攻撃した敵)


				/** このフレームの命中判定に使う敵 1 体(System の中で構造を変えないので、ポインタはこの System の間有効) */
				struct EnemyTarget
				{
					aq::ecs::EntityHandle        handle;
					EnemyComponent*              enemy     = nullptr;
					MoverComponent*              mover     = nullptr;
					aq::ecs::TransformComponent* transform = nullptr;
					const EnemyDef*              def       = nullptr;
				};


				/**
				 * 頭上の文字の作成を遅延コマンドで積む(System の中では CreateEntity しない。02 §6)。
				 * 作られるのはこのフレームの System がすべて終わったあと(02 §0)。
				 */
				void RequestFloatingText(const char* content, const aq::math::Vector4& color, const aq::math::Vector3& position)
				{
					// 遅延コマンドの実行は後なので、文字は値で持たせる(長すぎる分は切る)。
					struct TextValue
					{
						char data[FLOATING_TEXT_SIZE] = {};
					};
					TextValue value;
					std::snprintf(value.data, sizeof(value.data), "%s", content);

					aq::ecs::EntityContext::Get().RequestCreateEntity<FloatingTextComponent>(
						[value, color, position](aq::ecs::Entity entity)
						{
							auto* text = entity.GetComponent<FloatingTextComponent>();
							if (text == nullptr) { return; }
							std::memcpy(text->text, value.data, sizeof(text->text));
							text->color     = color;
							text->position  = position;
							text->remaining = FLOATING_TEXT_LIFETIME;
						});
				}


				/**
				 * 撃破の経験値を足す(01 §6.2)。とどめを刺したときに 1 回だけ呼ぶ。
				 * レベルが上がったら新しいレベルの値でステータスを計算し直し、最大 HP / MP が増えた分を現在値にも足す。
				 * healOnLevelUp ならそのあと全回復する。通知は最終レベルで 1 件だけ積む(複数レベル同時でも 1 件)。
				 */
				void GrantExp(PlayerStatsComponent& stats, NotificationComponent* notification, const int32_t gained, const GrowthTable& growth)
				{
					if (gained <= 0) { return; }

					const int32_t oldMaxHp = stats.maxHp;
					const int32_t oldMaxMp = stats.maxMp;

					int32_t       level  = stats.level;
					int32_t       exp    = stats.exp;
					const int32_t levels = rules::AddExp(level, exp, gained, growth);
					stats.level = level;
					stats.exp   = exp;

					// 自動確認用。書式は固定(05)。最大レベルでは必要量の代わりに MAX。
					if (stats.level >= growth.maxLevel) {
						aq::StartupMarkf("[md] exp: +%d level=%d exp=%d/MAX", gained, stats.level, stats.exp);
					} else {
						aq::StartupMarkf("[md] exp: +%d level=%d exp=%d/%d", gained, stats.level, stats.exp,
						                 rules::NextExp(stats.level, growth));
					}

					if (levels <= 0) { return; }

					// 前の値に足すのではなく、新しいレベルの値で計算し直す(01 §6.2)。
					stats.SetStats(rules::StatsAtLevel(stats.level, growth));
					stats.hp = std::min(stats.maxHp, stats.hp + std::max(0, stats.maxHp - oldMaxHp));
					stats.mp = std::min(stats.maxMp, stats.mp + std::max(0, stats.maxMp - oldMaxMp));
					if (growth.healOnLevelUp) {
						stats.hp = stats.maxHp;
						stats.mp = stats.maxMp;
					}

					// 自動確認用。書式は固定(05)。
					aq::StartupMarkf("[md] levelup: level=%d maxHp=%d attack=%g hp=%d",
					                 stats.level, stats.maxHp, static_cast<double>(stats.attack), stats.hp);

					// 通知の文言は 04 §2。
					if (notification != nullptr) {
						char text[NOTIFICATION_TEXT_SIZE];
						std::snprintf(text, sizeof(text), "レベルが %d に上がった!", stats.level);
						notification->Push(text);
					}
				}


				/**
				 * ヒットストップを指示する(遅延コマンド。止まるのは次のフレームから。06 §5)。
				 * targetName / targetIndex はログ用(プレイヤーは "player"、index は負)
				 */
				void RequestHitStop(const aq::ecs::EntityHandle& handle, const float seconds, const char* targetName, const int32_t targetIndex)
				{
					aq::ecs::EntityContext::Get().RequestFreezeEntity(handle, seconds);

					// 自動確認用。書式は固定(05・06 §5)。
					if (targetIndex < 0) {
						aq::StartupMarkf("[md] hitstop: target=%s seconds=%.2f", targetName, static_cast<double>(seconds));
					} else {
						aq::StartupMarkf("[md] hitstop: target=%s#%d seconds=%.2f", targetName, targetIndex, static_cast<double>(seconds));
					}
				}


				/** 光線の壁越しの判定で、始点を光線の先端から離す距離 [m](先端は壁の面の上) */
				static constexpr float BEAM_END_GAP = 0.05f;

				/** 爆発の範囲を示す板の高さと厚み [m] */
				static constexpr float BLAST_BOX_HEIGHT = 0.06f;


				/** ログの by= に出す魔法 ID(表に無ければ "?") */
				const char* GetMagicId(const MagicTable* magicTable, const int32_t magicIndex)
				{
					if (magicTable == nullptr || magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable->magics.size())) {
						return "?";
					}
					return magicTable->magics[static_cast<uint32_t>(magicIndex)].id.c_str();
				}
			}


			void CombatSystem::Update()
			{
				// 結果が出ていたら(Cleared / Dead)何もしない。敵の攻撃でプレイヤーの HP が減るのもここだけなので、
				// 結果が出たフレームの次から HP は減らない(IsGameplayActive が結果欄を見る。02 §2・§9)。
				// 結果を書く StairsSystem(#9)・PlayerHealthSystem(#7)はこの System より後に動くので、
				// 結果が出たフレームの中で、結果を書いたあとにこの System が動くことは無い。
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				auto*       result  = context.GetSingletonComponent<DungeonResultComponent>();
				if (session == nullptr || result == nullptr || !session->enemyTable || !session->growth || !session->attributeTable) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				auto* playerStats     = context.GetComponent<PlayerStatsComponent>(session->playerHandle);
				auto* playerIntent    = context.GetComponent<AttackIntentComponent>(session->playerHandle);
				auto* playerTransform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
				auto* playerMover     = context.GetComponent<MoverComponent>(session->playerHandle);
				if (playerStats == nullptr || playerIntent == nullptr || playerTransform == nullptr || playerMover == nullptr) { return; }

				// 無くても戦闘は続ける(通知だけ出さない)。
				auto* notification = context.GetComponent<NotificationComponent>(session->playerHandle);
				// 無ければ回避していない扱い。
				auto* playerDodge = context.GetComponent<DodgeComponent>(session->playerHandle);

				const EnemyTable&     enemyTable     = *session->enemyTable;
				const GrowthTable&    growth         = *session->growth;
				const MagicTable*     magicTable     = session->magicTable.get();
				const AttributeTable& attributeTable = *session->attributeTable;
				const float           playerX        = playerTransform->position.x;
				const float           playerZ        = playerTransform->position.z;

				// 命中判定の相手(倒れていない敵)を集める。倒れた印は下の処理の中でも立つので、使う直前にも確かめる。
				std::vector<EnemyTarget> targets;
				aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
					{
						if (enemy->state == EnemyState::Defeated) { return; }
						if (enemy->defIndex < 0 || enemy->defIndex >= static_cast<int32_t>(enemyTable.enemies.size())) { return; }

						EnemyTarget target;
						target.handle    = entity.GetHandle();
						target.enemy     = enemy;
						target.mover     = mover;
						target.transform = transform;
						target.def       = &enemyTable.enemies[static_cast<uint32_t>(enemy->defIndex)];
						targets.push_back(target);
					});

				// プレイヤーの攻撃が敵に当たったときの処理(物理・Cone・Nova・弾で共通。ダメージの出口を 1 か所にする。02 §6)。
				// 相性(rules::CanDamage)を見るのはここだけ。合わなければダメージ 0 で、HP は減らさず「無効」を出し、ひるみは与える(01 §2.4)。
				// HP を減らし、文字を出し、HP 0 なら撃破(倒れた印 + 破棄 + 撃破数 + 経験値)、残ればひるませる。
				// 倒れた印を立てた敵は、このあとの処理(弾・同じフレームの別の攻撃)でも当たらないので、撃破と経験値は 1 回だけ。
				// ダメージが通ったらヒットストップを指示する(06 §5)。byProjectile なら撃ったプレイヤーは遠いので止めない。
				const aq::ecs::EntityHandle playerHandle = session->playerHandle;
				const rules::GridMap        grid         = GetBlockingGridMap(*session);   // 魔法を壁越しに当てない(14 §3.2)
				auto applyHit = [&](EnemyTarget& target, const int32_t damage, const Attribute attackAttribute, const char* by,
				                    float awayX, float awayZ, const bool byProjectile)
				{
					EnemyComponent& enemy = *target.enemy;
					const EnemyDef& def   = *target.def;
					const float     x     = target.transform->position.x;
					const float     z     = target.transform->position.z;

					const bool    effective = rules::CanDamage(enemy.attribute, attackAttribute, attributeTable);
					const int32_t dealt     = effective ? damage : 0;
					enemy.hp = std::max(0, enemy.hp - dealt);

					// 自動確認用。書式は固定(05)。相性が合わないときは damage=0(HP は変わらない)。
					aq::StartupMarkf("[md] hit: attacker=player target=%s#%d damage=%d hp=%d by=%s",
					                 def.id.c_str(), enemy.enemyIndex, dealt, enemy.hp, by);

					const aq::math::Vector3 textPosition(x, def.GetHeadHeight() + FLOATING_TEXT_HEAD_MARGIN, z);
					if (effective) {
						char text[FLOATING_TEXT_SIZE];
						std::snprintf(text, sizeof(text), "%d", dealt);
						RequestFloatingText(text, FLOATING_TEXT_DAMAGE_COLOR, textPosition);
					} else {
						RequestFloatingText(FLOATING_TEXT_IMMUNE, FLOATING_TEXT_IMMUNE_COLOR, textPosition);
					}

					// 被弾の演出(08 §2.3)。通れば hit、無効なら guard を敵の中心に出す(fx 未設定なら何も出ない)。
					const aq::math::Vector3 fxPosition(x, def.scale * 0.5f, z);
					if (effective && dealt > 0) {
						RequestFx(def.fx.hit, FxKind::EnemyHit, def.id.c_str(), fxPosition, 0.0f);
					} else {
						RequestFx(def.fx.guard, FxKind::EnemyGuard, def.id.c_str(), fxPosition, 0.0f);
					}

					// ダメージ 0 では倒れない(経験値・撃破も起きない)。生きている敵の HP は 1 以上なので、通ったときだけ 0 になりうる。
					if (dealt > 0 && enemy.hp <= 0) {
						// 倒れた印を立てる。破棄は EnemyAISystem が、縮みの猶予(defeatTimer)が尽きてから積む(08 §2.4)。
						enemy.state              = EnemyState::Defeated;
						enemy.stateTimer         = 0.0f;
						enemy.defeatTimer        = ENEMY_DEFEAT_TIME;
						target.mover->velocity   = aq::math::Vector3::Zero;
						RequestFx(def.fx.defeat, FxKind::EnemyDefeat, def.id.c_str(), fxPosition, 0.0f);
						result->killCount += 1;
						aq::StartupMarkf("[md] defeated: %s#%d", def.id.c_str(), enemy.enemyIndex);

						// 経験値はとどめのここで 1 回だけ入る(倒れた印の付いた敵は呼ぶ側で弾くので二重に渡さない)。
						GrantExp(*playerStats, notification, static_cast<int32_t>(std::lround(def.exp)), growth);

						// とどめ: 倒れる敵は破棄されるのでプレイヤーだけ止める。弾のとどめでは止めない。
						if (!byProjectile) {
							RequestHitStop(playerHandle, HITSTOP_KILL, "player", -1);
						}
						return;
					}

					// ダメージが通った命中: 敵と(近くで殴った・撃ったなら)プレイヤーを止める。ダメージ 0 では止めない(G-04)。
					if (dealt > 0) {
						RequestHitStop(target.handle, HITSTOP_HIT, def.id.c_str(), enemy.enemyIndex);
						if (!byProjectile) {
							RequestHitStop(playerHandle, HITSTOP_HIT, "player", -1);
						}
					}

					enemy.hitTimer   = effective && dealt > 0 ? ENEMY_HIT_REACT_TIME : ENEMY_GUARD_REACT_TIME;
					enemy.hitGuarded = !(effective && dealt > 0);

					// 効かない攻撃に動じない敵は、光るだけで、予備動作と攻撃のあとの隙を続ける(09 §16.3.1)。
					if (def.unflinching && enemy.hitGuarded && (enemy.state == EnemyState::Windup || enemy.state == EnemyState::Attack)) { return; }

					// ひるむ(01 §2.4)。押される向きは呼ぶ側が決める(長さ 0 なら押さない向きのまま)。
					const float awayLength = std::sqrt(awayX * awayX + awayZ * awayZ);
					if (awayLength > 1.0e-4f) {
						awayX /= awayLength;
						awayZ /= awayLength;
					}
					enemy.state      = EnemyState::Stagger;
					enemy.stateTimer = def.staggerTime;
					enemy.knockbackX = awayX;
					enemy.knockbackZ = awayZ;
				};

				// 当たった敵ごとの魔法の演出(14 §5.1)。効いたときだけ、足元へ出す。
				auto requestTargetFx = [&](const EnemyTarget& target, const int32_t magicIndex, const Attribute attribute)
				{
					if (magicTable == nullptr || magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable->magics.size())) { return; }
					if (!rules::CanDamage(target.enemy->attribute, attribute, attributeTable)) { return; }

					const MagicDef& def = magicTable->magics[static_cast<uint32_t>(magicIndex)];
					RequestFx(def.fx.target, FxKind::Target, def.id.c_str(), aq::math::Vector3(target.transform->position.x, 0.0f, target.transform->position.z), 0.0f);
				};

				// 1. プレイヤーの AttackIntent(物理の扇・魔法の Cone の扇・Nova の円)× 敵の円。
				//    同じ 1 回の攻撃(通し番号)は同じ敵に 1 回だけ当たる。
				//    倒れた敵(印のあるもの)は、このあとの処理でも次のフレーム以降も当たらない(02 §3.3)。
				if (playerIntent->shape != AttackShape::None) {
					const AttackIntentComponent& intent  = *playerIntent;
					const bool                   isMagic = intent.magicIndex >= 0;
					const char*                  by      = isMagic ? GetMagicId(magicTable, intent.magicIndex) : HIT_BY_MELEE;

					for (EnemyTarget& target : targets) {
						EnemyComponent& enemy = *target.enemy;
						if (enemy.state == EnemyState::Defeated) { continue; }
						if (enemy.lastHitPlayerSerial == intent.serial) { continue; }

						const float x      = target.transform->position.x;
						const float z      = target.transform->position.z;
						const float radius = target.mover->radius;
						bool        hit    = false;
						float       fromX  = intent.centerX;   // 壁越しかどうかを調べる始点
						float       fromZ  = intent.centerZ;
						switch (intent.shape) {
						case AttackShape::Fan:
							hit = rules::IsCircleInFan(intent.centerX, intent.centerZ, intent.yaw, intent.radius, intent.angleDeg, x, z, radius);
							break;
						case AttackShape::Circle:
							hit = rules::IsCircleOverlap(intent.centerX, intent.centerZ, intent.radius, x, z, radius);
							break;
						case AttackShape::Beam:
							{
								hit = rules::IsCircleInBeam(intent.centerX, intent.centerZ, intent.yaw, intent.radius, intent.width, x, z, radius);

								// 光線は、軸の上で敵に一番近い点から調べる(壁の面の上に来ないよう、少し手前で止める)
								const float dirX    = std::sin(intent.yaw);
								const float dirZ    = std::cos(intent.yaw);
								const float forward = std::clamp((x - fromX) * dirX + (z - fromZ) * dirZ, 0.0f, std::max(0.0f, intent.radius - BEAM_END_GAP));
								fromX += dirX * forward;
								fromZ += dirZ * forward;
							}
							break;
						default:
							break;
						}
						if (!hit || (isMagic && !rules::IsLineClear(grid, fromX, fromZ, x, z))) { continue; }

						enemy.lastHitPlayerSerial = intent.serial;

						const int32_t damage = isMagic
						                     ? rules::CalcMagicDamage(intent.magicPower, intent.attack, target.def->defense)
						                     : rules::CalcMeleeDamage(intent.attack, target.def->defense);

						// 押される向きは攻撃の中心から敵へ。重なっていれば攻撃の向き。
						float awayX = x - playerX;
						float awayZ = z - playerZ;
						if (awayX * awayX + awayZ * awayZ <= 1.0e-8f) {
							awayX = std::sin(intent.yaw);
							awayZ = std::cos(intent.yaw);
						}
						if (isMagic) { requestTargetFx(target, intent.magicIndex, intent.attribute); }
						applyHit(target, damage, intent.attribute, by, awayX, awayZ, false);
					}
				}
				playerIntent->shape = AttackShape::None;

				// 爆発(14 §3.2)。消えた弾の印を下ろし、円の中の敵に 1 回ずつ当てる。
				auto applyBlast = [&](ProjectileComponent& projectile, const aq::math::Vector3& center)
				{
					projectile.blastPending = false;

					int32_t hits = 0;
					for (EnemyTarget& target : targets) {
						if (target.enemy->state == EnemyState::Defeated) { continue; }

						const float x = target.transform->position.x;
						const float z = target.transform->position.z;
						if (!rules::IsCircleOverlap(center.x, center.z, projectile.blast, x, z, target.mover->radius)) { continue; }
						if (!rules::IsLineClear(grid, center.x, center.z, x, z)) { continue; }

						// 押される向きは中心から外へ。重なっていれば弾の進む向き。
						float awayX = x - center.x;
						float awayZ = z - center.z;
						if (awayX * awayX + awayZ * awayZ <= 1.0e-8f) {
							awayX = projectile.velocityX;
							awayZ = projectile.velocityZ;
						}
						++hits;
						requestTargetFx(target, projectile.magicIndex, projectile.attribute);
						applyHit(target, rules::CalcMagicDamage(projectile.power, projectile.magicStat, target.def->defense), projectile.attribute,
						         GetMagicId(magicTable, projectile.magicIndex), awayX, awayZ, true);
					}

					// 爆発の絵は、弾の hit(消えた所で出している)。指定が無い魔法だけ、範囲が分かる属性色の板を出す。
					const bool hasHitFx = magicTable != nullptr && projectile.magicIndex >= 0 && projectile.magicIndex < static_cast<int32_t>(magicTable->magics.size())
					                   && magicTable->magics[static_cast<uint32_t>(projectile.magicIndex)].fx.hit.IsSet();
					if (!hasHitFx) {
						RequestAreaBox(aq::math::Vector3(center.x, BLAST_BOX_HEIGHT, center.z),
						               aq::math::Vector3(projectile.blast * 2.0f, BLAST_BOX_HEIGHT, projectile.blast * 2.0f), 0.0f,
						               GetAttributeColor(&attributeTable, projectile.attribute));
					}

					// 自動確認用。書式は固定(14 §6.0)。
					aq::StartupMarkf("[md] blast: magic=%s cause=%s pos=(%.2f,%.2f) hits=%d", GetMagicId(magicTable, projectile.magicIndex),
					                 projectile.blastCause, static_cast<double>(center.x), static_cast<double>(center.z), hits);
				};

				// 2. 消えていない弾 × 敵の円。弾は最初に当たった敵 1 体(重なった中で一番近い敵)で消える。
				//    消えた印を立てるので、同じ弾が 2 回当たることはない。消えた弾(ProjectileSystem が壁で消したもの)は無視する。
				aq::ecs::Foreach<ProjectileComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, ProjectileComponent* projectile, aq::ecs::TransformComponent* transform)
					{
						// 壁・射程切れで消えたばかりの、爆発する弾(ProjectileSystem が印を立てる)。
						if (projectile->blastPending) { applyBlast(*projectile, transform->position); }
						if (projectile->consumed) { return; }

						const float  px      = transform->position.x;
						const float  pz      = transform->position.z;
						EnemyTarget* nearest = nullptr;
						float        nearestDistSq = 0.0f;
						for (EnemyTarget& target : targets) {
							if (target.enemy->state == EnemyState::Defeated) { continue; }

							const float x = target.transform->position.x;
							const float z = target.transform->position.z;
							if (!rules::IsCircleOverlap(px, pz, projectile->radius, x, z, target.mover->radius)) { continue; }

							const float distSq = (x - px) * (x - px) + (z - pz) * (z - pz);
							if (nearest == nullptr || distSq < nearestDistSq) {
								nearest       = &target;
								nearestDistSq = distSq;
							}
						}
						if (nearest == nullptr) { return; }

						// 命中した弾: 消えた印を立て、同時に破棄を積む(02 §3.3)。相性が合わずダメージが 0 の敵に当たっても消える。
						projectile->consumed = true;
						context.RequestDestroyEntity(entity.GetHandle());
						RequestProjectileHitFx(magicTable, projectile->magicIndex, transform->position);

						// 爆発する弾は、直撃のダメージを出さず、爆発に置き換える(二重に当てない)。
						if (projectile->blast > 0.0f) {
							projectile->blastCause = "Enemy";
							applyBlast(*projectile, transform->position);
							return;
						}

						const int32_t damage = rules::CalcMagicDamage(projectile->power, projectile->magicStat, nearest->def->defense);
						applyHit(*nearest, damage, projectile->attribute, GetMagicId(magicTable, projectile->magicIndex),
						         projectile->velocityX, projectile->velocityZ, true);
					});

				// ジャスト回避が成立したとき(12 §2.3)。生きている敵を 1 体ずつ止める(グループで止めると IsFrozen で分からない)。止まるのは次のフレームから。
				auto applyJustDodge = [&](const char* typeId, const int32_t enemyIndex)
				{
					playerDodge->justDone = true;

					int32_t frozen = 0;
					for (const EnemyTarget& target : targets) {
						if (target.enemy->state == EnemyState::Defeated) { continue; }
						context.RequestFreezeEntity(target.handle, growth.dodge.justFreeze);
						target.enemy->justFreezeTimer = growth.dodge.justFreeze;
						++frozen;
					}

					// MP は間を空けて回復する。満タンで増えなかったときは、待ちを始めない。
					int32_t mpGain = 0;
					if (playerDodge->mpWait <= 0.0f) {
						mpGain = std::min(static_cast<int32_t>(std::lround(growth.dodge.justMp)), std::max(0, playerStats->maxMp - playerStats->mp));
						playerStats->mp += mpGain;
						if (mpGain > 0) { playerDodge->mpWait = growth.dodge.justMpInterval; }
					}

					// 魔法陣は主人公に付いて動き、衝撃波はその場に残る(粒の simulationSpace で分ける)。
					RequestFx(growth.dodge.fx.just, FxKind::Dodge, "JustDodge", aq::math::Vector3(playerX, 0.0f, playerZ), 0.0f, playerHandle, false, true);
					if (notification != nullptr) { notification->Push("", NotificationKind::JustDodge); }

					// 自動確認用。書式は固定(05)。
					aq::StartupMarkf("[md] dodge: just attacker=%s#%d t=%.3f mp=+%d frozen=%d", typeId, enemyIndex,
					                 static_cast<double>(playerDodge->elapsed), mpGain, frozen);
				};

				// 3. 敵の円・扇 × プレイヤーの円。無敵時間中は当たらない。このフレームに倒れた敵の攻撃は出ない。
				aq::ecs::Foreach<EnemyComponent, AttackIntentComponent>(
					[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, AttackIntentComponent* intent)
					{
						if (intent->shape == AttackShape::None) { return; }

						// 読んだら「なし」に戻す(当たらなくても戻す)。
						const AttackShape shape = intent->shape;
						intent->shape = AttackShape::None;

						if (enemy->state == EnemyState::Defeated) { return; }

						const char* typeId = "?";
						if (enemy->defIndex >= 0 && enemy->defIndex < static_cast<int32_t>(enemyTable.enemies.size())) {
							const EnemyDef& def = enemyTable.enemies[static_cast<uint32_t>(enemy->defIndex)];
							typeId = def.id.c_str();
							// 攻撃の演出は当たり外れによらず出す(無敵時間中も。08 §2.4)。武器の動きに合わせられるよう、敵の向きで出す。
							RequestFx(def.attacks[enemy->attackIndex].fxAttack, FxKind::EnemyAttack, typeId,
							          aq::math::Vector3(intent->centerX, 0.05f, intent->centerZ), intent->yaw);
						}

						if (playerStats->hp <= 0 || playerStats->invincibleTimer > 0.0f) { return; }
						// 扇は、体が重なっていても向きを見る(予測の扇の外では当てない。09 §16.3.1)。
						auto isInside = [&](const float px, const float pz)
						{
							return (shape == AttackShape::Fan)
							     ? rules::IsCircleInFan(intent->centerX, intent->centerZ, intent->yaw, intent->radius, intent->angleDeg,
							                            px, pz, playerMover->radius, false)
							     : rules::IsCircleOverlap(intent->centerX, intent->centerZ, intent->radius, px, pz, playerMover->radius);
						};
						const bool hit = isInside(playerX, playerZ);

						// ジャスト回避(12 §2.3)。範囲の外へ抜けていても、回避を出した位置が範囲の中なら成立する。
						if (playerDodge != nullptr && playerDodge->IsActive()
						 && rules::IsJustDodge(growth.dodge, playerDodge->elapsed, playerDodge->justDone, hit, isInside(playerDodge->startX, playerDodge->startZ))) {
							applyJustDodge(typeId, enemy->enemyIndex);
							return;
						}
						if (!hit) { return; }

						// 回避の無敵(12 §2.1)。
						if (playerDodge != nullptr && rules::IsDodgeInvincible(growth.dodge, playerDodge->elapsed)) {
							aq::StartupMarkf("[md] dodge: evaded attacker=%s#%d t=%.3f", typeId, enemy->enemyIndex, static_cast<double>(playerDodge->elapsed));
							return;
						}
						if (IsDebugInvincible()) { return; }   // デバッグ用の無敵(HP を減らさない)

						const int32_t damage = rules::CalcEnemyDamage(intent->attack, playerStats->defense);
						playerStats->hp              = std::max(0, playerStats->hp - damage);
						playerStats->invincibleTimer = growth.invincibleTime;

						// 自動確認用。書式は固定(05)。
						aq::StartupMarkf("[md] hit: attacker=%s#%d target=player damage=%d hp=%d",
						                 typeId, enemy->enemyIndex, damage, playerStats->hp);

						// 当てられたプレイヤーと、当てた敵を止める(06 §5)。
						RequestHitStop(playerHandle, HITSTOP_HURT, "player", -1);
						RequestHitStop(entity.GetHandle(), HITSTOP_HURT, typeId, enemy->enemyIndex);
					});
			}
		}
	}
}
