#pragma once
#include "MagicDungeon/Data/DungeonData.h"
#include "MagicDungeon/Data/EnemyTable.h"
#include "MagicDungeon/Data/GrowthTable.h"
#include "MagicDungeon/Data/MagicTable.h"
#include "MagicDungeon/Rules/GridCollision.h"
#include <cstdint>
#include <memory>
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * ダンジョン 1 回分の共有状態(02 §3.1)。セッションエンティティ 1 体だけに載せ、
			 * EntityContext::GetSingletonComponent で取る。
			 * **メインスレッドの状態クラス(DungeonFlow)だけが書く。** System は const で読むだけ。
			 */
			class DungeonSessionComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DungeonSessionComponent);

			public:
				/** 一時停止(クリア画面・ゲームオーバー画面・魔法メニュー)。System には次のフレームから効く */
				bool gameplayPaused = false;

				/** 読み込んだダンジョン。ワールドが無い間は空 */
				std::shared_ptr<const DungeonData> dungeon;

				/** 読み込んだ敵表(Enemy.json)と成長表(Growth.json)。ワールドが無い間は空 */
				std::shared_ptr<const EnemyTable>  enemyTable;
				std::shared_ptr<const GrowthTable> growth;

				/** 読み込んだ魔法表(Magic.json)。魔法は表の添字で指す。ワールドが無い間は空 */
				std::shared_ptr<const MagicTable>  magicTable;

				/** プレイヤーのハンドル */
				aq::ecs::EntityHandle playerHandle;

				/**
				 * 通れないマスの表(02 §4)。rules::GridMap の並び(段 cz = ワールドの Z の順)。
				 * 作成時に決めて変えない。扉が開いて変わる分は P5 で別の配列に持つ
				 */
				std::vector<uint8_t> blockedTiles;


			public:
				/** 当たり判定に渡す表。ワールドが無いときは表が空(どこも通れない) */
				rules::GridMap GetGridMap() const
				{
					rules::GridMap map;
					if (!dungeon || blockedTiles.empty()) { return map; }
					map.blocked  = blockedTiles.data();
					map.width    = dungeon->width;
					map.height   = dungeon->height;
					map.tileSize = dungeon->tileSize;
					return map;
				}

				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/** ダンジョンの結果 */
			enum class DungeonResult : uint8_t
			{
				None,
				Cleared,
				Dead,
			};




			/**
			 * ダンジョンの結果欄(02 §3.1)。セッションエンティティに載せる。
			 * **System が書き、メインスレッドの InGameState が読む。** 書く System は 1 つの値につき 1 つ
			 * (結果の Cleared は StairsSystem、Dead は PlayerHealthSystem、撃破数は CombatSystem)。
			 */
			class DungeonResultComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DungeonResultComponent);

			public:
				DungeonResult result = DungeonResult::None;

				/** 倒した敵の数 */
				int32_t killCount = 0;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * ゲームの System が動いてよいか(02 §6 の実行条件)。
			 * ワールドがある・一時停止していない・結果がまだ出ていない、のすべてを満たすと true。
			 * PlayerInputSystem / DungeonCameraSystem / FloatingTextSystem 以外の System は、false のとき何もしない。
			 */
			inline bool IsGameplayActive()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				const auto* result  = context.GetSingletonComponent<const DungeonResultComponent>();
				if (session == nullptr || result == nullptr) { return false; }
				if (!session->dungeon) { return false; }
				return !session->gameplayPaused && result->result == DungeonResult::None;
			}
		}
	}
}
