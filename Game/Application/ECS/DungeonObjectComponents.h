#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 階段の印(02 §3.3)。見た目は同じエンティティの StaticMeshComponent(md_stairs.obj。09 §11)
			 */
			class StairsComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::StairsComponent);

			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/** 宝箱に立つ光の粒(中身の段階 2・3。14 §4)。Tools/GenerateMagicEffects.py が作る */
			static constexpr const char* CHEST_GLOW_LEVEL2_PATH = "Assets/MagicDungeon/Effects/Chest_Glow2.particle";
			static constexpr const char* CHEST_GLOW_LEVEL3_PATH = "Assets/MagicDungeon/Effects/Chest_Glow3.particle";


			/**
			 * 宝箱(02 §3.3)。InteractSystem が開け、中身の魔法を rules::AcquireMagic で渡す。
			 * 見た目は同じエンティティの StaticMeshComponent(本体。md_chest_body.obj)と、別のエンティティのふた(ChestLidComponent)。
			 * 開いたら ChestLidSystem がふたを回す(09 §11.2)
			 */
			class ChestComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::ChestComponent);

			public:
				/** 宝箱 ID(地図の文字 'a'〜'z') */
				char chestId = 0;

				/** 中身の魔法(MagicTable の添字)。-1 は中身なし(作成時に決める) */
				int32_t magicIndex = -1;

				/** 開いたか。開いた宝箱はもう開けられない(01 §7) */
				bool opened = false;

				/** ふたのエンティティ(作るときに DungeonFlow が書く。ChestLidSystem は IsValid で確かめてから触る) */
				aq::ecs::EntityHandle lidHandle;

				/** 強い魔法の宝箱に立つ光(粒。14 §4)。1 段階目の宝箱には無い(無効なハンドル)。開けたら InteractSystem が消す */
				aq::ecs::EntityHandle glowHandle;

				/** ふたが開き始めてからの秒(ChestLidSystem だけが書く) */
				float lidOpenTime = 0.0f;

				/** 自動確認用のログを出したか(開いている途中・開き切ったとき。ChestLidSystem だけが書く) */
				bool lidMidLogged    = false;
				bool lidOpenedLogged = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 宝箱のふたの印(09 §11.2)。ふたのエンティティ(StaticMeshComponent。原点は蝶番)に載せる。
			 * 前のワールドのふたが残っていないかを数えるのに使う(DungeonFlow::CreateWorld の `stale lids`)
			 */
			class ChestLidComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::ChestLidComponent);

			public:
				/** 宝箱 ID(地図の文字 'a'〜'z') */
				char chestId = 0;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 扉の 1 マス(02 §3.3)。扉は地図の '1'〜'9' のマスごとに 1 エンティティで、同じ扉 ID のエンティティが複数ある
			 * (1 つの扉が複数マスにまたがる)。見た目は同じエンティティの StaticMeshComponent(md_box_uv.obj + 扉の絵。09 §11)。
			 * DoorSystem だけが書く: 条件の部屋の敵(倒れた印の無いもの)が 0 になったら開き、箱を床の下へ沈め、
			 * DoorGridComponent のこのマスを通れるようにする。
			 */
			class DoorComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DoorComponent);

			public:
				/** 扉 ID(地図の文字 '1'〜'9') */
				char doorId = 0;

				/** 開く条件の部屋(DungeonData::rooms の添字。作成時に openWhenCleared の部屋 ID から引く)。-1 は開かない */
				int32_t roomIndex = -1;

				/** 塞いでいるマス(地図の [x, y]。x は列、y は行) */
				int32_t tileX = 0;
				int32_t tileY = 0;

				/** 開いたか。開いた扉は閉じない */
				bool opened = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 壁に付けた松明(09 §11.9)。本体のエンティティ(StaticMeshComponent)に載せる。炎のパーティクルは別のエンティティ。
			 * 作るときに DungeonFlow が書き、TorchLightSystem が読んで、主人公に近いものだけ点光源にする(書かない)。
			 * 開始の演出(TitleIntro。13)は、火を消すのに lit を下ろし、本体も炎も無い灯りだけのものを置いて強さと位置を書き換える。
			 */
			class TorchComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::TorchComponent);

			public:
				/** 点光源の位置(ワールド。炎の少し前) */
				aq::math::Vector3 lightPosition;

				/** 点光源の色・基準の強さ・届く距離 [m] */
				aq::math::Vector3 lightColor = aq::math::Vector3(1.0f, 1.0f, 1.0f);
				float             lightIntensity = 1.0f;
				float             lightRange     = 1.0f;

				/** 通し番号(地図を y → x、壁のマスごとに向き 0〜3 の順に調べた順。距離が同じときの順と揺れの位相に使う) */
				int32_t serialIndex = 0;

				/** 火が点いているか。false なら点光源の候補から外す */
				bool lit = true;

				/** 炎のパーティクルのエンティティ(無ければ無効) */
				aq::ecs::EntityHandle flameHandle;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * ダンジョンのカメラの状態。カメラ用のエンティティ 1 体に載せ、DungeonCameraSystem だけが書く。
			 * ワールドと一緒に作り直すので、作り直したときは作成時の値(スタート位置)から追い始める。
			 */
			class DungeonCameraComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DungeonCameraComponent);

			public:
				/** 追っている注視点(指数平滑で主人公の位置へ寄せる) */
				aq::math::Vector3 focus;

				/** カメラの向き(Y 軸回り [rad]。0 で +Z を向く。大きくすると右へ回る)。プレイヤーの視点操作で変わる。
				    最初は +X(スタートの部屋から通路が伸びる向き)を向く */
				float yaw = 1.5707963f;

				/** カメラの仰角 [度](注視点から見たカメラの高さの角度。0 で水平、大きいほど上から見下ろす) */
				float pitchDeg = 18.0f;

				/** 仰角の上限 [度]。天井の高さから、ワールドを作ったときに決める(DungeonCameraSystem::CalcPitchMaxDeg。09 §3) */
				float pitchMaxDeg = 55.0f;

				/** 光線の魔法で、カメラを右へずらしている割合(0〜1。14 §5.1) */
				float beamShift = 0.0f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
