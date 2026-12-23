#include "stdafx.h"
#include "GridCollision.h"
#include <algorithm>
#include <cmath>
#include <limits>


namespace app
{
	namespace md
	{
		namespace rules
		{
			namespace
			{
				/** 接しているだけ(重なりが誤差程度)のマスを重なりとみなさないための余裕 [m] */
				static constexpr float CONTACT_EPSILON = 1.0e-4f;

				/** 1 回の呼び出しで分ける回数の上限(異常な移動量で止まらなくなるのを防ぐ) */
				static constexpr int32_t MAX_SUB_STEP_COUNT = 64;


				/** 座標をマスの番号にする */
				int32_t ToCell(const float value, const float tileSize)
				{
					return static_cast<int32_t>(std::floor(value / tileSize));
				}


				/**
				 * 軸 1 本ぶんの押し戻し。主軸(動かした軸)の座標 main を、副軸の座標 side を見ながら押し戻す。
				 * 主軸の移動 step で入り込んだぶん(step 以下の深さ)だけを戻す。それより深い重なりは
				 * 副軸の誤差で接しているだけのものなので戻さない(戻すと壁沿いの移動で引っかかる)。
				 * @param isAxisX true なら主軸は X、副軸は Z
				 * @return 押し戻したか
				 */
				bool PushOutAxis(const GridMap& grid, float& main, const float side,
				                 const float step, const float radius, const bool isAxisX)
				{
					if (step == 0.0f) { return false; }

					const float   tileSize  = grid.tileSize;
					const int32_t mainCell0 = ToCell(main - radius, tileSize);
					const int32_t mainCell1 = ToCell(main + radius, tileSize);
					const int32_t sideCell0 = ToCell(side - radius, tileSize);
					const int32_t sideCell1 = ToCell(side + radius, tileSize);

					bool hit = false;
					for (int32_t sideCell = sideCell0; sideCell <= sideCell1; ++sideCell) {
						for (int32_t mainCell = mainCell0; mainCell <= mainCell1; ++mainCell) {
							const bool blocked = isAxisX ? grid.IsBlocked(mainCell, sideCell)
							                             : grid.IsBlocked(sideCell, mainCell);
							if (!blocked) { continue; }

							// 副軸で円がマスの範囲からどれだけ外にいるか。半径以上なら重ならない。
							const float sideMin = static_cast<float>(sideCell) * tileSize;
							const float sideMax = sideMin + tileSize;
							float sideGap = 0.0f;
							if (side < sideMin)      { sideGap = sideMin - side; }
							else if (side > sideMax) { sideGap = side - sideMax; }
							if (sideGap >= radius - CONTACT_EPSILON) { continue; }

							// この副軸の位置で、円が主軸方向に届く幅(角では半径より短くなる)。
							const float reach   = std::sqrt(radius * radius - sideGap * sideGap);
							const float mainMin = static_cast<float>(mainCell) * tileSize;
							const float mainMax = mainMin + tileSize;

							if (step > 0.0f) {
								// + 方向へ動いた: マスの手前(min 側)へ戻す
								const float limit = mainMin - reach;
								const float depth = main - limit;
								if (depth > 0.0f && depth <= step + CONTACT_EPSILON) {
									main = limit;
									hit  = true;
								}
							} else {
								// - 方向へ動いた: マスの奥(max 側)へ戻す
								const float limit = mainMax + reach;
								const float depth = limit - main;
								if (depth > 0.0f && depth <= -step + CONTACT_EPSILON) {
									main = limit;
									hit  = true;
								}
							}
						}
					}
					return hit;
				}
			}


			CircleMoveResult ResolveCircleVsGrid(const GridMap& grid,
			                                     const float x, const float z,
			                                     const float moveX, const float moveZ,
			                                     const float radius)
			{
				CircleMoveResult result;
				result.x = x;
				result.z = z;

				if (radius <= 0.0f || grid.tileSize <= 0.0f) {
					// 円として扱えないときは押し戻さずに動かす(呼び出し側の設定の誤り)。
					result.x += moveX;
					result.z += moveZ;
					return result;
				}

				// 1 回の移動量が半径を超えないよう分ける(1 回で壁のマスを飛び越えないため)。
				// 回数は float のまま上限で抑えてから整数にする(大きすぎる値を整数にすると未定義になるため)。
				const float   distance  = std::sqrt(moveX * moveX + moveZ * moveZ);
				const float   rawCount  = std::ceil(distance / radius);
				const int32_t stepCount = std::max(static_cast<int32_t>(1),
					static_cast<int32_t>(std::min(rawCount, static_cast<float>(MAX_SUB_STEP_COUNT))));

				const float stepX = moveX / static_cast<float>(stepCount);
				const float stepZ = moveZ / static_cast<float>(stepCount);

				for (int32_t i = 0; i < stepCount; ++i) {
					// X と Z を別々に動かして押し戻す(壁に沿って滑る)。
					result.x += stepX;
					if (PushOutAxis(grid, result.x, result.z, stepX, radius, true)) {
						result.hitX = true;
					}

					result.z += stepZ;
					if (PushOutAxis(grid, result.z, result.x, stepZ, radius, false)) {
						result.hitZ = true;
					}
				}
				return result;
			}


			GridRayHit RaycastGrid(const GridMap& grid, const float x, const float z, const float dirX, const float dirZ, const float maxDistance)
			{
				GridRayHit  result;
				const float length = std::sqrt(dirX * dirX + dirZ * dirZ);
				if (length <= 0.0f || grid.tileSize <= 0.0f) { return result; }

				const float tileSize = grid.tileSize;
				const float dx       = dirX / length;
				const float dz       = dirZ / length;
				int32_t     cellX    = ToCell(x, tileSize);
				int32_t     cellZ    = ToCell(z, tileSize);
				if (grid.IsBlocked(cellX, cellZ)) { return result; }

				// マスの境目を、始点から近い順にたどる。next は次の境目までの距離、span は境目の間隔(どちらも線に沿った長さ)。
				static constexpr float NEVER = std::numeric_limits<float>::max();
				const int32_t stepX = (dx > 0.0f) ? 1 : -1;
				const int32_t stepZ = (dz > 0.0f) ? 1 : -1;
				const float   edgeX = static_cast<float>(dx > 0.0f ? cellX + 1 : cellX) * tileSize;
				const float   edgeZ = static_cast<float>(dz > 0.0f ? cellZ + 1 : cellZ) * tileSize;
				const float   spanX = (dx != 0.0f) ? tileSize / std::fabs(dx) : NEVER;
				const float   spanZ = (dz != 0.0f) ? tileSize / std::fabs(dz) : NEVER;
				float         nextX = (dx != 0.0f) ? (edgeX - x) / dx : NEVER;
				float         nextZ = (dz != 0.0f) ? (edgeZ - z) / dz : NEVER;

				// 範囲外は通れないマスなので、必ず止まる。
				while (true) {
					const bool  crossX   = nextX < nextZ;
					const float distance = crossX ? nextX : nextZ;
					if (distance > maxDistance) { return result; }

					if (crossX) {
						cellX += stepX;
						nextX += spanX;
					} else {
						cellZ += stepZ;
						nextZ += spanZ;
					}
					if (!grid.IsBlocked(cellX, cellZ)) { continue; }

					result.hit      = true;
					result.x        = x + dx * distance;
					result.z        = z + dz * distance;
					result.normalX  = crossX ? static_cast<float>(-stepX) : 0.0f;
					result.normalZ  = crossX ? 0.0f : static_cast<float>(-stepZ);
					result.distance = distance;
					result.cellX    = cellX;
					result.cellZ    = cellZ;
					return result;
				}
			}


			bool IsLineClear(const GridMap& grid, const float fromX, const float fromZ, const float toX, const float toZ)
			{
				if (grid.tileSize <= 0.0f || grid.IsBlocked(ToCell(fromX, grid.tileSize), ToCell(fromZ, grid.tileSize))) { return false; }

				const float dx = toX - fromX;
				const float dz = toZ - fromZ;
				return !RaycastGrid(grid, fromX, fromZ, dx, dz, std::sqrt(dx * dx + dz * dz)).hit;
			}


			PairSeparation SeparatePair(const float ax, const float az, const float aRadius, const bool aFrozen,
			                            const float bx, const float bz, const float bRadius, const bool bFrozen)
			{
				PairSeparation result;
				if (aFrozen && bFrozen) { return result; }

				float       dx       = bx - ax;
				float       dz       = bz - az;
				float       distance = std::sqrt(dx * dx + dz * dz);
				const float minDist  = aRadius + bRadius;
				if (distance >= minDist) { return result; }

				const float overlap = minDist - distance;

				// ちょうど同じ位置なら、決まった向き(+X)に離す。
				if (distance <= 1.0e-4f) {
					dx       = 1.0f;
					dz       = 0.0f;
					distance = 1.0f;
				}
				const float dirX = dx / distance;
				const float dirZ = dz / distance;

				// 止まっている方は動かさず、動ける方が重なりの全量を受け持つ(止まった敵が押されて動かないように)。
				const float aShare = aFrozen ? 0.0f : (bFrozen ? 1.0f : 0.5f);
				const float bShare = bFrozen ? 0.0f : (aFrozen ? 1.0f : 0.5f);
				result.aMoveX = -dirX * overlap * aShare;
				result.aMoveZ = -dirZ * overlap * aShare;
				result.bMoveX =  dirX * overlap * bShare;
				result.bMoveZ =  dirZ * overlap * bShare;
				return result;
			}
		}
	}
}
