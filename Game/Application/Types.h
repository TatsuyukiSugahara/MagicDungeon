#pragma once
#include "ECS/GroupMask.h"


namespace app
{
	namespace md
	{
		/**
		 * グループのビットの一覧(06 §1。エンジン設計 §2.2)。ビットの数値はここだけに書き、
		 * コンポーネントの宣言・停止マスク・System はここの名前を使う。
		 * 「対象」(エンティティ)はビット 0〜7、「処理」(System)は 8〜15 に分けるのはこのアプリの規則。
		 */
		namespace group
		{
			/** 対象: プレイヤー(PlayerComponent::EntityGroupBits) */
			static constexpr aq::ecs::GroupMask PLAYER     = aq::ecs::GroupBit(0);
			/** 対象: 敵(EnemyComponent::EntityGroupBits) */
			static constexpr aq::ecs::GroupMask ENEMY      = aq::ecs::GroupBit(1);
			/** 対象: 弾(ProjectileComponent::EntityGroupBits) */
			static constexpr aq::ecs::GroupMask PROJECTILE = aq::ecs::GroupBit(2);

			/** 処理: 一時停止の間は何もしない System(GetGroupBits で返す)。IsGameplayActive もこのビットで一時停止を判定する */
			static constexpr aq::ecs::GroupMask GAMEPLAY   = aq::ecs::GroupBit(8);

			/** まとまり: プレイヤー・敵・弾 */
			static constexpr aq::ecs::GroupMask ACTORS         = PLAYER | ENEMY | PROJECTILE;
			/** まとまり: 一時停止(魔法メニュー・クリア・ゲームオーバー)で止めるもの */
			static constexpr aq::ecs::GroupMask PAUSE_GAMEPLAY = GAMEPLAY | ACTORS;

			static_assert(aq::ecs::GroupMasksAreUnique({ PLAYER, ENEMY, PROJECTILE, GAMEPLAY }), "グループのビットが重なっている");


			/** 1 ビットだけのマスクのビット番号 */
			constexpr uint32_t GetBitIndex(aq::ecs::GroupMask mask)
			{
				uint32_t index = 0;
				while (mask > 1) {
					mask >>= 1;
					++index;
				}
				return index;
			}


			/** デバッグ表示用に、ビット番号へ名前を付ける(起動時に 1 回。付けなくても動く) */
			inline void RegisterGroupNames()
			{
				aq::ecs::GroupRegistry::SetName(GetBitIndex(PLAYER),     "PLAYER");
				aq::ecs::GroupRegistry::SetName(GetBitIndex(ENEMY),      "ENEMY");
				aq::ecs::GroupRegistry::SetName(GetBitIndex(PROJECTILE), "PROJECTILE");
				aq::ecs::GroupRegistry::SetName(GetBitIndex(GAMEPLAY),   "GAMEPLAY");
			}
		}
	}
}
