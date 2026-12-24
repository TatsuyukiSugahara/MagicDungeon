#include "stdafx.h"
#include "Reachability.h"
#include "Attribute.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			namespace
			{
				/** 部屋の敵すべてに、物理か集めた魔法のどれかでダメージが通るか(敵がいない部屋は true) */
				bool CanClearRoom(const DungeonData&            dungeon,
				                  const EnemyTable&             enemies,
				                  const AttributeTable&         attributes,
				                  const std::vector<Attribute>& attacks,
				                  const std::string&            roomId)
				{
					for (const DungeonData::Enemy& placement : dungeon.enemies) {
						if (placement.room != roomId) { continue; }

						const EnemyDef* def = enemies.Find(placement.type);
						if (def == nullptr) { return false; }
						Attribute enemyAttr = Attribute::None;
						if (!ParseAttribute(def->attribute, enemyAttr)) { return false; }

						bool damaged = false;
						for (const Attribute attack : attacks) {
							if (CanDamage(enemyAttr, attack, attributes)) {
								damaged = true;
								break;
							}
						}
						if (!damaged) { return false; }
					}
					return true;
				}


				/** 進行が止まるまで扉を開けて、歩いて届くマスを塗る(並びは行 × 幅 + 列)。地図が空なら空 */
				std::vector<uint8_t> PaintReachable(const DungeonData& dungeon, const EnemyTable& enemies, const MagicTable& magics, const AttributeTable& attributes)
				{
					const int32_t width  = dungeon.width;
					const int32_t height = dungeon.height;
					if (width <= 0 || height <= 0) { return {}; }

					// 開いたとみなした扉(地図の文字 '1'〜'9' の添字)。開いた扉は床と同じに通れる
					bool doorOpened[10] = {};

					// 物理(属性なしの攻撃)は最初から使える
					std::vector<Attribute> attacks;
					attacks.push_back(Attribute::None);
					bool chestTaken[26] = {};

					std::vector<uint8_t> reached(static_cast<uint32_t>(width) * static_cast<uint32_t>(height), 0);
					std::vector<int32_t>     stack;

					bool changed = true;
					while (changed) {
						changed = false;

						// 開いている扉だけを通って、スタートから歩けるマスを塗り直す
						std::fill(reached.begin(), reached.end(), static_cast<uint8_t>(0));
						stack.clear();
						stack.push_back(dungeon.startY * width + dungeon.startX);
						reached[static_cast<uint32_t>(dungeon.startY * width + dungeon.startX)] = 1;
						while (!stack.empty()) {
							const int32_t index = stack.back();
							stack.pop_back();
							const int32_t x = index % width;
							const int32_t y = index / width;

							static constexpr int32_t DX[4] = { 1, -1, 0, 0 };
							static constexpr int32_t DY[4] = { 0, 0, 1, -1 };
							for (int32_t d = 0; d < 4; ++d) {
								const int32_t nx = x + DX[d];
								const int32_t ny = y + DY[d];
								if (nx < 0 || ny < 0 || nx >= width || ny >= height) { continue; }
								const uint32_t next = static_cast<uint32_t>(ny * width + nx);
								if (reached[next] != 0) { continue; }

								const char tile = dungeon.TileAt(nx, ny);
								if (tile == '#') { continue; }
								if (tile >= '1' && tile <= '9' && !doorOpened[tile - '0']) { continue; }

								reached[next] = 1;
								stack.push_back(static_cast<int32_t>(next));
							}
						}

						// 届いた宝箱の魔法を集める
						for (int32_t y = 0; y < height; ++y) {
							for (int32_t x = 0; x < width; ++x) {
								if (reached[static_cast<uint32_t>(y * width + x)] == 0) { continue; }
								const char tile = dungeon.TileAt(x, y);
								if (tile < 'a' || tile > 'z' || chestTaken[tile - 'a']) { continue; }
								chestTaken[tile - 'a'] = true;

								for (const DungeonData::Chest& chest : dungeon.chests) {
									if (chest.id != tile) { continue; }
									const int32_t magicIndex = magics.IndexOf(chest.magic);
									Attribute attr = Attribute::None;
									if (magicIndex >= 0 && ParseAttribute(magics.magics[static_cast<uint32_t>(magicIndex)].attribute, attr)) {
										attacks.push_back(attr);
										changed = true;
									}
									break;
								}
							}
						}

						// 開けられるようになった扉を開く
						for (const DungeonData::Door& door : dungeon.doors) {
							if (door.id < '1' || door.id > '9' || doorOpened[door.id - '0']) { continue; }
							if (CanClearRoom(dungeon, enemies, attributes, attacks, door.openWhenCleared)) {
								doorOpened[door.id - '0'] = true;
								changed = true;
							}
						}
					}

					return reached;
				}
			}


			bool CanReachStairs(const DungeonData& dungeon, const EnemyTable& enemies, const MagicTable& magics, const AttributeTable& attributes)
			{
				const std::vector<uint8_t> reached = PaintReachable(dungeon, enemies, magics, attributes);
				return !reached.empty() && reached[static_cast<uint32_t>(dungeon.stairsY * dungeon.width + dungeon.stairsX)] != 0;
			}


			bool CanReachChest(const DungeonData& dungeon, const EnemyTable& enemies, const MagicTable& magics, const AttributeTable& attributes,
			                   const char chestId)
			{
				const std::vector<uint8_t> reached = PaintReachable(dungeon, enemies, magics, attributes);
				for (uint32_t i = 0; i < static_cast<uint32_t>(reached.size()); ++i) {
					const int32_t index = static_cast<int32_t>(i);
					if (dungeon.TileAt(index % dungeon.width, index / dungeon.width) == chestId) { return reached[i] != 0; }
				}
				return false;
			}
		}
	}
}
