#pragma once
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/GrowthTable.h"
#include "Data/MagicTable.h"
#include "Resource/ParticleSystemData.h"
#include "Rules/GridCollision.h"
#include "Types.h"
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
				/** 読み込んだダンジョン。ワールドが無い間は空 */
				std::shared_ptr<const DungeonData> dungeon;

				/** 読み込んだ敵表(Enemy.json)と成長表(Growth.json)。ワールドが無い間は空 */
				std::shared_ptr<const EnemyTable>  enemyTable;
				std::shared_ptr<const GrowthTable> growth;

				/** 読み込んだ魔法表(Magic.json)。魔法は表の添字で指す。ワールドが無い間は空 */
				std::shared_ptr<const MagicTable>  magicTable;

				/** 読み込んだ相性表(Attribute.json。相性と表示色)。ワールドが無い間は空 */
				std::shared_ptr<const AttributeTable> attributeTable;

				/** 先読みした魔法のエフェクトの .particle(07 D-9。撃った瞬間にロード待ちが起きないよう保持する) */
				std::vector<aq::res::RefParticleSystemResource> fxResources;

				/** 魔法ごとの属性(MagicTable の添字で引く。MagicDef::attribute を読み込みのあとで ParseAttribute したもの) */
				std::vector<Attribute> magicAttributes;

				/** プレイヤーのハンドル */
				aq::ecs::EntityHandle playerHandle;

				/**
				 * 静的な壁だけの通れないマスの表(02 §4)。rules::GridMap の並び(段 cz = ワールドの Z の順)。
				 * 作成時に決めて変えない。扉のマスは通れるマスとして入っている(閉じている扉は DoorGridComponent が足す)
				 */
				std::vector<uint8_t> blockedTiles;


			public:
				/**
				 * 静的な壁だけの表。扉を見ないので、当たり判定には GetBlockingGridMap を使うこと。
				 * ワールドが無いときは表が空(どこも通れない)
				 */
				rules::GridMap GetStaticGridMap() const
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
			 * 扉の状態を足した通れないマスの表(02 §4。扉だけが動的に変わる)。セッションエンティティに載せる。
			 * blockedTiles は「静的な壁(DungeonSessionComponent::blockedTiles)+ 閉じている扉のマス」で、並びは同じ。
			 * **System の中では DoorSystem だけが書く**(扉が開いたら、そのマスを通れるようにする)。
			 * ほかの System は GetBlockingGridMap で読むだけ。DoorSystem は MovementSystem より後に動くので、
			 * 移動は前フレームの扉の状態を読む。作成時(全部の扉を閉じた状態)と破棄時は、メインスレッドの DungeonFlow が書く。
			 */
			class DoorGridComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DoorGridComponent);

			public:
				/** 静的な壁 + 閉じている扉のマス。ワールドが無い間は空 */
				std::vector<uint8_t> blockedTiles;


			public:
				/** 地図のマス [x, y](x は列、y は行)を通れない / 通れるにする。範囲外は何もしない */
				void SetBlocked(const DungeonData& dungeon, const int32_t x, const int32_t y, const bool blocked)
				{
					if (x < 0 || y < 0 || x >= dungeon.width || y >= dungeon.height) { return; }

					const uint32_t index = static_cast<uint32_t>(dungeon.height - 1 - y) * static_cast<uint32_t>(dungeon.width)
					                     + static_cast<uint32_t>(x);
					if (index >= blockedTiles.size()) { return; }
					blockedTiles[index] = blocked ? 1 : 0;
				}

				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * ゲームの System が動いてよいか(02 §6 の実行条件)。
			 * ワールドがある・一時停止していない・結果がまだ出ていない、のすべてを満たすと true。
			 * PlayerInputSystem / DungeonCameraSystem / FloatingTextSystem / EffectSystem 以外の System は、false のとき何もしない。
			 * 一時停止は停止マスクの GAMEPLAY で見る(06 §3)。停止マスクを書くのはメインスレッドの DungeonFlow だけで、
			 * System が動いている間は変わらない
			 */
			inline bool IsGameplayActive()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				const auto* result  = context.GetSingletonComponent<const DungeonResultComponent>();
				if (session == nullptr || result == nullptr) { return false; }
				if (!session->dungeon) { return false; }
				if ((context.GetPausedMask() & group::GAMEPLAY) != 0) { return false; }
				return result->result == DungeonResult::None;
			}


			/**
			 * 魔法メニュー中か(一時停止していて、結果がまだ出ていない)。
			 * 結果が出たあと(クリア・ゲームオーバーの画面)も一時停止するが、残った演出や倒れかけの敵を片付ける System
			 * (EffectSystem・EnemyAISystem の撃破の縮み)は、そのときは進める(08 §2.4)。メニュー中だけ止めるためにこれを見る
			 */
			inline bool IsMenuPaused()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const auto* result  = context.GetSingletonComponent<const DungeonResultComponent>();
				const bool  noResult = (result == nullptr) || (result->result == DungeonResult::None);
				return (context.GetPausedMask() & group::GAMEPLAY) != 0 && noResult;
			}


			/**
			 * 当たり判定(移動・弾・カメラの壁よけ)に渡す表(02 §4)。閉じている扉を壁として含む(DoorGridComponent)。
			 * 扉の表が無い・大きさが合わないときは静的な壁だけの表を返す。ワールドが無いときは表が空(どこも通れない)
			 */
			inline rules::GridMap GetBlockingGridMap(const DungeonSessionComponent& session)
			{
				rules::GridMap map = session.GetStaticGridMap();
				if (map.blocked == nullptr) { return map; }

				const auto* doorGrid = aq::ecs::EntityContext::Get().GetSingletonComponent<const DoorGridComponent>();
				if (doorGrid != nullptr && doorGrid->blockedTiles.size() == session.blockedTiles.size()) {
					map.blocked = doorGrid->blockedTiles.data();
				}
				return map;
			}
		}
	}
}
