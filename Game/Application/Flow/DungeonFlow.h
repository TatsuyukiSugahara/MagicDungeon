#pragma once
#include "Resource/ParticleSystemData.h"
#include <memory>
#include <vector>


namespace app
{
	namespace md
	{
		class DungeonFlow;
		struct AttributeTable;
		struct DungeonData;
		struct EnemyTable;
		struct GrowthTable;
		struct MagicTable;


		/**
		 * マジックダンジョンの状態の基底。1 状態 1 クラスで表現する。
		 * 状態を増やすときは、このクラスを継承した状態を足すだけでよい(中央の switch を編集しない)。
		 * AquaDash の IGameState と同じ流儀で、md 用に別に定義している。
		 */
		class IDungeonState
		{
		public:
			virtual ~IDungeonState() = default;

			/** 状態の名前。入るたびにログへ出す */
			virtual const char* GetName() const = 0;

			virtual void OnEnter (DungeonFlow& /*flow*/)                    {}
			virtual void OnUpdate(DungeonFlow& /*flow*/, const float /*dt*/) {}
			virtual void OnExit  (DungeonFlow& /*flow*/)                    {}
		};




		/**
		 * マジックダンジョンの最上位進行。状態オブジェクト(IDungeonState 派生)を 1 つ保持して駆動する状態機械。
		 * AquaDash の GameFlow と違いシングルトンにせず、MagicDungeonModule が所有する。
		 * セッションエンティティと、ダンジョンのワールド(作ったエンティティのハンドル一覧)の持ち主(02 §1・§8)。
		 */
		class DungeonFlow
		{
		// ── メンバ変数 ──
		private:
			/** 状態関連 */
			std::unique_ptr<IDungeonState> current_;
			std::unique_ptr<IDungeonState> pending_;   // 次状態 (Update 境界で適用し、更新中の自己破棄を避ける)

			/** セッションエンティティ(DungeonSessionComponent + DungeonResultComponent + DoorGridComponent。02 §3.1・§4) */
			aq::ecs::EntityHandle sessionHandle_;

			/** ワールドとして作ったエンティティ(壊すときに使う。02 §8.2) */
			std::vector<aq::ecs::EntityHandle> worldEntities_;

			/** 床・壁・天井の絵のアセット(OBJ・PNG。ワールドの間だけ持つ。09 §11.2) */
			std::vector<std::shared_ptr<aq::res::ResourceBase>> artResources_;


		// ── メンバ関数 ──
		public:
			DungeonFlow();
			~DungeonFlow();


		public:
			/** UI 画面の登録 + 初期状態(タイトル)の開始。生成の後に一度呼ぶ */
			void Initialize();

			/** Initialize の対。現在の状態を終えて破棄する */
			void Finalize();

			void Update(const float dt);

			/** 状態遷移。次の Update 境界で current_ を差し替える (状態の OnUpdate 内から安全に呼べる) */
			void ChangeState(std::unique_ptr<IDungeonState> next);


		public:
			/**
			 * ダンジョンのワールドを作る(02 §8.2)。メインスレッドの System の外で呼ぶので、遅延コマンドを使わずに作る。
			 * 前のワールドは呼ぶ前に DestroyWorld で壊しておくこと。
			 * ダンジョンの敵の種類と宝箱の中身の魔法は、呼ぶ前に敵表・魔法表にあることを確かめておくこと
			 * (無い敵は作らない。無い魔法の宝箱は中身なしになる)。敵と魔法の属性の文字列も、呼ぶ前に ParseAttribute で
			 * 解けることを確かめておくこと(解けなければ None として作る)。
			 * artResources は床・壁・天井・松明の絵のアセット。呼ぶ前に ArtLoader で全部読み終えておくこと(読み終えてからメッシュを登録する)。
			 * 呼び出し側が先に読み、ここでワールドの間だけ持つ(DestroyWorld で放す)。
			 */
			void CreateWorld(const std::shared_ptr<const DungeonData>&    dungeon,
			                 const std::shared_ptr<const EnemyTable>&     enemyTable,
			                 const std::shared_ptr<const GrowthTable>&    growth,
			                 const std::shared_ptr<const MagicTable>&     magicTable,
			                 const std::shared_ptr<const AttributeTable>& attributeTable,
			                 const std::vector<aq::res::RefParticleSystemResource>& fxResources,
			                 const std::vector<std::shared_ptr<aq::res::ResourceBase>>& artResources);

			/**
			 * タイトル画面の背景の 3D の場面を作る(11 §16.4.3)。床・壁・松明・がれきと、ゴールの方を向く魔女の後ろ姿だけ。
			 * 前のワールドは呼ぶ前に DestroyWorld で壊しておくこと。artResources は呼ぶ前に ArtLoader で全部読み終えておくこと。
			 * カメラの位置は書かない(呼び出し側が同じフレームのうちにメインカメラへ書く)。
			 * 作れなかったら false(作りかけのエンティティは worldEntities_ にあり、DestroyWorld で壊れる)。
			 */
			bool CreateTitleWorld(const std::shared_ptr<const DungeonData>& dungeon,
			                      const std::vector<std::shared_ptr<aq::res::ResourceBase>>& artResources);

			/**
			 * 主人公(タイトルでは魔女)のモデルが描ける状態か。モデルの読み込みはワールドを作った後も続くので、
			 * 暗転を明けるのをこれまで待つ(待たないと、明けた後に突然現れる。11 §18.7)
			 */
			bool IsPlayerModelReady() const;

			/**
			 * ワールドを壊す(02 §8.3)。一覧のエンティティと、System が途中で作った頭上の文字・弾・演出の破棄を積み、
			 * セッションを空にし、レンダースレッドと GPU を待ってから確定する。
			 * ワールドが無ければ何もしない。
			 */
			void DestroyWorld();

			/** 一時停止を書く(停止マスクの PAUSE_GAMEPLAY。メインスレッドの状態クラスだけが呼ぶ。System には次のフレームから効く) */
			void SetGameplayPaused(const bool paused);

			/** ワールドと一緒に壊すエンティティを足す(開始の演出の光と粒。13 §4)。System の外でだけ呼ぶこと */
			void AddWorldEntity(const aq::ecs::EntityHandle handle);

			/** 環境光とディレクショナルを、既定の scale 倍にする(開始の演出の暗転。13 §3)。ワールドを作ると既定へ戻る */
			static void SetSceneLightScale(const float scale);


		private:
			/** 状態に入る。ログを出してから OnEnter を呼ぶ */
			void EnterState();

			/**
			 * 床・壁・天井 → 壁の松明 → 部屋の隅のがれきを作る(11 §16.4.3)。作ったエンティティは worldEntities_ に積む。
			 * 絵のアセットは ArtLoader で読み終えてから呼ぶこと。
			 * logPrefix は自動確認用ログの接頭辞(`[md] <logPrefix>: floor=…`。ワールドは "world"、タイトルは "title")。
			 * hasStairs が true なら、階段のマスの床と奥の壁を空ける(階段のモデルが入る。09 §17)。
			 */
			void BuildStage(const DungeonData& data, const char* logPrefix, const bool hasStairs);

			/**
			 * 魔女のモデル・材質・影・トゥーン・アニメの登録と待機の再生・揺れものを設定する(11 §16.4.3)。
			 * TransformComponent・SkeletalMeshComponent・AnimationComponent・SpringBoneComponent だけを使う(位置は呼ぶ前に決めておく)。
			 */
			void SetupWitchModel(aq::ecs::Entity& entity);
		};
	}
}
