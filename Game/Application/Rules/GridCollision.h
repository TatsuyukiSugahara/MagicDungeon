#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * 当たり判定に使う通れないマスの表(02 §4)。データは持たず、呼び出し側の配列を指すだけ。
			 * マスはワールドの向きに合わせて数える: 列 cx は X が [cx * tileSize, (cx + 1) * tileSize)、
			 * 段 cz は Z が [cz * tileSize, (cz + 1) * tileSize)。blocked[cz * width + cx] が 0 以外なら通れない。
			 * 範囲外は通れないマスとして扱う。
			 * ECS・UI・描画に依存しない(自己テストに入れるため)。
			 */
			struct GridMap
			{
				const uint8_t* blocked  = nullptr;
				int32_t        width    = 0;
				int32_t        height   = 0;
				float          tileSize = 1.0f;

				/** 表のほかに、もう 1 マスだけ通れなくするマス(歩けないが、弾とカメラは通す階段の穴。09 §17)。-1 なら無し */
				int32_t extraX = -1;
				int32_t extraZ = -1;


				/** マスが通れないか。範囲外と表が無いときは通れない */
				bool IsBlocked(const int32_t cx, const int32_t cz) const
				{
					if (blocked == nullptr) { return true; }
					if (cx < 0 || cz < 0 || cx >= width || cz >= height) { return true; }
					if (cx == extraX && cz == extraZ) { return true; }
					return blocked[cz * width + cx] != 0;
				}
			};




			/**
			 * 円を動かした結果
			 */
			struct CircleMoveResult
			{
				float x    = 0.0f;   // 動かしたあとの中心 X
				float z    = 0.0f;   // 動かしたあとの中心 Z
				bool  hitX = false;  // X 方向に押し戻されたか
				bool  hitZ = false;  // Z 方向に押し戻されたか
			};


			/**
			 * 円(中心 x, z・半径 radius)を (moveX, moveZ) だけ動かし、通れないマスから押し戻す(02 §4)。
			 * X と Z を別々に動かして押し戻すので、壁に斜めに当たると壁に沿って滑る。
			 * 1 回の移動量が半径を超えるときは、半径以下の小さな移動に分けて動かす(壁のすり抜けを防ぐ)。
			 * 状態を持たない純粋な関数。
			 * @param grid   通れないマスの表
			 * @param x      動かす前の中心 X
			 * @param z      動かす前の中心 Z
			 * @param moveX  X の移動量 [m]
			 * @param moveZ  Z の移動量 [m]
			 * @param radius 円の半径 [m](0 より大きく、tileSize の半分より小さいこと)
			 * @return 動かしたあとの中心と、押し戻しがあったか
			 */
			CircleMoveResult ResolveCircleVsGrid(const GridMap& grid,
			                                     const float x, const float z,
			                                     const float moveX, const float moveZ,
			                                     const float radius);


			/**
			 * 線を飛ばして、最初に当たった壁の面(07 §11)
			 */
			struct GridRayHit
			{
				bool    hit      = false;
				float   x        = 0.0f;   // 当たった点 X
				float   z        = 0.0f;   // 当たった点 Z
				float   normalX  = 0.0f;   // 面の向き(壁から外へ)。X か Z のどちらかが ±1
				float   normalZ  = 0.0f;
				float   distance = 0.0f;   // 始点からの距離 [m]
				int32_t cellX    = 0;      // 当たったマス(GridMap の並び)
				int32_t cellZ    = 0;
			};


			/**
			 * (x, z) から向き (dirX, dirZ) へ線を飛ばし、最初に入る通れないマスの面を返す(07 §11)。
			 * 始点が通れないマスの中・maxDistance までに当たらない・向きが 0 のときは hit = false。
			 * 状態を持たない純粋な関数。
			 * @param dirX, dirZ  向き(長さは 1 でなくてよい)
			 * @param maxDistance 線の長さ [m]
			 */
			GridRayHit RaycastGrid(const GridMap& grid, const float x, const float z, const float dirX, const float dirZ, const float maxDistance);


			/**
			 * 2 点の間に通れないマスが無いか(魔法を壁越しに当てない。14 §3.2)。始点が通れないマスの中なら false。
			 * 状態を持たない純粋な関数。
			 */
			bool IsLineClear(const GridMap& grid, const float fromX, const float fromZ, const float toX, const float toZ);


			/**
			 * 2 つの円を離す量(押し合い。01 §2.3)
			 */
			struct PairSeparation
			{
				float aMoveX = 0.0f;  // A の移動量 X [m]
				float aMoveZ = 0.0f;  // A の移動量 Z [m]
				float bMoveX = 0.0f;  // B の移動量 X [m]
				float bMoveZ = 0.0f;  // B の移動量 Z [m]
			};


			/**
			 * 重なった 2 つの円(敵どうし)を離す量を決める(06 §4)。重なっていなければ全部 0。
			 * 両方動ける → 重なりの半分ずつ / 片方だけ止まっている → 止まっている方は 0、動ける方が全量 / 両方止まっている → 全部 0。
			 * ちょうど同じ位置なら、決まった向き(B を +X)に離す(結果を毎回同じにするため)。
			 * マス目での押し戻しはしない(呼び出し側が ResolveCircleVsGrid に渡す)。状態を持たない純粋な関数。
			 * @param aFrozen A が止まっている(ヒットストップ)か
			 * @param bFrozen B が止まっているか
			 */
			PairSeparation SeparatePair(const float ax, const float az, const float aRadius, const bool aFrozen,
			                            const float bx, const float bz, const float bRadius, const bool bFrozen);
		}
	}
}
