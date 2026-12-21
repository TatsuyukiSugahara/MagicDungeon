#pragma once
#include <cstdint>
#include <string>
#include <vector>


namespace app
{
	namespace md
	{
		/**
		 * ダンジョン 1 つ分の静的なデータ(`*.dungeon.json` の読み込み結果。03 §6)。
		 * 読み込んだあとは変更しない値として共有する。ECS・UI・描画に依存しない(自己テストに入れるため)。
		 * マス [x, y] の x は列(左から)、y は行(上から)。ワールドでは上の行ほど奥(+Z)、左ほど -X。
		 */
		struct DungeonData
		{
			struct Room
			{
				std::string id;
				int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // 両端を含むマス
			};

			struct Door
			{
				char        id = 0;                   // 地図上の数字 '1'〜'9'
				std::string openWhenCleared;          // この部屋の敵が全滅したら開く(Room::id)
			};

			struct Chest
			{
				char        id = 0;                   // 地図上の文字 'a'〜'z'
				std::string magic;                    // 中身の魔法 ID(Magic.json は P4 で読む。ここでは文字列のまま)
			};

			struct Enemy
			{
				std::string type;
				int32_t         x = 0, y = 0;
				std::string room;                     // 空なら部屋に属さない
			};

			std::string              name;
			float                    tileSize   = 2.0f;
			float                    wallHeight = 3.0f;
			std::vector<std::string> map;             // 全行同じ長さ
			int32_t                      width  = 0;
			int32_t                      height = 0;
			int32_t                      startX = 0, startY = 0;
			int32_t                      stairsX = 0, stairsY = 0;
			std::vector<Room>        rooms;
			std::vector<Door>        doors;
			std::vector<Chest>       chests;
			std::vector<Enemy>       enemies;
			std::vector<std::string> startMagics;     // 評価用: 最初から持っている魔法 ID(省略できる。03 §4)

			/** マスの文字。範囲外は '#'(壁)として返す */
			char TileAt(int32_t x, int32_t y) const
			{
				if (x < 0 || y < 0 || x >= width || y >= height) { return '#'; }
				return map[static_cast<uint32_t>(y)][static_cast<uint32_t>(x)];
			}

			/** マスの中心のワールド X / Z。上の行ほど奥(+Z) */
			float TileCenterX(int32_t x) const { return (static_cast<float>(x) + 0.5f) * tileSize; }
			float TileCenterZ(int32_t y) const { return (static_cast<float>(height - 1 - y) + 0.5f) * tileSize; }
		};


		/**
		 * `*.dungeon.json` を読んで検証する。成功したら true。
		 * 失敗したら false を返し、error に「ファイル名・項目・理由」を日本語で入れる(呼び出し側がログに出してタイトルへ戻す)。
		 * 検証: 行の長さが揃う / 地図の文字が定義済み(# . 1〜9 S G a〜z)/ S と G がちょうど 1 つ /
		 * 地図の扉・宝箱の文字と doors・chests 配列が食い違わない / 敵と宝箱の位置が範囲内で、敵が壁・扉のマスにいない /
		 * doors の openWhenCleared と enemies の room が rooms に存在する。
		 */
		bool LoadDungeonData(const std::string& path, DungeonData& out, std::string& error);

		/** `DungeonList.json`(`{ "start": "<パス>" }`)を読み、最初のダンジョンのパスを返す。失敗したら false */
		bool LoadDungeonListStart(const std::string& path, std::string& outDungeonPath, std::string& error);
	}
}
