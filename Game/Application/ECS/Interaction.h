#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			class DungeonSessionComponent;


			/** 調べる入力で反応する相手の種類 */
			enum class InteractTarget : uint8_t
			{
				None,
				Chest,    // 開いていない宝箱に届く
				Stairs,   // 階段のマスの縁にいる
			};


			/** FindInteractTarget の結果 */
			struct InteractQuery
			{
				InteractTarget        target = InteractTarget::None;
				aq::ecs::EntityHandle chest;   // target が Chest のときの宝箱
				aq::math::Vector3     position = { 0.0f, 0.0f, 0.0f };   // 対象(宝箱・階段)の位置。HUD の操作ガイドを頭上に出すため(11 §14)
			};


			/**
			 * プレイヤーの位置 (playerX, playerZ) で、調べる入力が何に反応するかを決める(02 §6 #8)。
			 * InteractSystem(処理)と InGameState(画面下の案内「[E / R2] 長押しで開ける」「[E / R2] 降りる」)の両方がこれを使い、
			 * 近さの条件を 1 か所にまとめる。
			 * - 宝箱: 開いていない宝箱のうち、中心までの距離が tileSize × CHEST_REACH_RATE 以下で一番近いもの 1 つ。
			 *   宝箱のマスは床なので、宝箱のマスの上と隣のマスから届く。
			 * - 階段: 階段のマスの縁にいる(縁からの距離が tileSize × STAIRS_REACH_RATE 以下。どの側からでもよい)。
			 *   階段は床に開いた穴で、マスの上には乗れない(09 §17)。
			 * - 両方に当たるときは宝箱を優先する(同じ調べる入力が両方に効かないように)。
			 * ECS を読むので、System の中か、そのフレームの System が終わったあとのメインスレッドで呼ぶ。
			 */
			InteractQuery FindInteractTarget(const DungeonSessionComponent& session, const float playerX, const float playerZ);


			/** 宝箱に届く距離(マスの大きさに対する倍率) */
			static constexpr float CHEST_REACH_RATE = 1.2f;

			/** 階段の縁から届く距離(マスの大きさに対する倍率。主人公の半径 0.4 m で縁に触れた所から、さらに 0.4 m) */
			static constexpr float STAIRS_REACH_RATE = 0.4f;

			/** 宝箱を開けるのに長押しする秒数(10 §4) */
			static constexpr float CHEST_HOLD_SECONDS = 1.0f;
		}
	}
}
