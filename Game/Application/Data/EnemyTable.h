#pragma once
#include <string>
#include <vector>
#include "FxDef.h"


namespace app
{
	namespace md
	{
		/**
		 * 敵のエフェクト(08 §4)。省略したものは指定なし(IsSet() が false)。
		 * hit: 被弾 / guard: ダメージ 0 の被弾 / defeat: 撃破。予備動作と攻撃の瞬間のものは EnemyAttackDef が持つ
		 */
		struct EnemyFx
		{
			FxDef hit;
			FxDef guard;
			FxDef defeat;
		};


		/** 敵 1 種類が持てる攻撃の数の上限(アニメの登録名を固定で用意するため) */
		static constexpr uint32_t MAX_ENEMY_ATTACK_COUNT = 4;


		/**
		 * 敵の攻撃 1 つ(03 §5.3、09 §16.3.1)。判定と予測は、角度が 0 なら自分を中心にした円、0 より大きければ前へ開く扇。
		 * attacks を書かない敵は、敵の項目(attackRange・windup・recovery・fx・model.anims.attack)から円の攻撃を 1 つ作る
		 */
		struct EnemyAttackDef
		{
			std::string id       = "Attack";  // ログと、評価用の指定(MD_DEBUG_ENEMY_ATTACK)に使う名前
			float       range    = 1.0f;      // 半径 [m](届く距離は、これ + プレイヤーの半径)
			float       angle    = 0.0f;      // 扇の全幅 [度]。0 なら円
			float       windup   = 0.5f;      // 予備動作の長さ [秒]
			float       recovery = 0.0f;      // 攻撃を出したあと動かない秒数。0 ならすぐ追跡へ戻る(09 §15.2)
			float       power    = 1.0f;      // 敵の攻撃力に掛ける
			float       weight   = 1.0f;      // 選ばれやすさ
			std::string anim;                 // 予備動作に入った瞬間に 1 回流すアニメの取り出し名(省略可)
			FxDef       fxWindup;             // 予備動作の間の演出(省略可)
			FxDef       fxAttack;             // 攻撃の瞬間の演出(省略可)

			bool IsFan() const { return angle > 0.0f; }
		};


		/**
		 * モデルの流れる模様(立体の水玉。03 §5.2、09 §14.8)。enabled が false なら模様なし(エンジンへ渡さない)。
		 * Data/ はエンジンの数学型に依存しないので、色・流れは float[3] で持つ。
		 */
		struct EnemyPatternDef
		{
			bool  enabled = false;            // pattern があるか
			float color[3] = { 1.0f, 1.0f, 1.0f };   // 模様の色(各 0〜1)
			float strength = 0.0f;            // 強さ [0,1]
			float cellSize = 0.2f;            // セルの大きさ [m](0 より大きい)
			float radius   = 0.3f;            // セルに対する球の半径の割合 (0, 0.5]
			float softness = 0.05f;           // 縁のぼかし(セルの割合)[0, 0.25]
			float flow[3]  = { 0.0f, 0.0f, 0.0f };   // 模様が流れる速さ [m/秒](モデルの空間。自由な数値)
		};


		/**
		 * 敵のモデル(03 §5.2、09 §14)。file が空なら「モデルなし」で、今の箱で描く(HasModel() が false)。
		 * パスはそのままエンジンへ渡す。アニメは FBX の中の取り出し名で、`<file>#<名前>` で読む。
		 */
		struct EnemyModelDef
		{
			std::string file;                 // FBX(必須)
			std::string albedo;               // 色のテクスチャ(必須)
			std::string metallicRoughness;    // 材質(R = metallic・G = roughness。省略可)
			std::string normal;               // 法線マップ(DirectX 形式。省略可)
			std::string emissive;             // 発光のテクスチャ(省略可。09 §15.2)
			float       emissiveScale = 1.0f; // 発光の強さ(0 以上。省略時 1。ブルームでにじませるには 1 より大きくする)
			std::string animIdle;             // 待機のループ(必須)
			std::string animMove;             // 移動のループ(必須)
			EnemyPatternDef pattern;          // 流れる模様(省略可。省略時は enabled が false)
			std::string spring;               // 揺れもの(SpringBoneSettings の JSON のパス。省略可。09 §14.10)
			float       tint   = -1.0f;       // ふだん属性の表示色を重ねる強さ [0,1]。負なら省略(None は 0、ほかは共通の強さ。09 §15.2)
			float       height = 0.0f;        // 頭の高さ [m](ダメージの文字を出す高さ)。0 なら省略(EnemyDef::scale を使う)

			bool HasModel() const { return !file.empty(); }
		};


		/**
		 * 敵 1 種類の定義(03 §5)。ECS・UI・描画に依存しない。
		 */
		struct EnemyDef
		{
			std::string id;
			std::string name;
			std::string attribute = "None";   // None / Fire / Wind / Ice / Thunder / Light / Dark(P5 で使う)
			float hp = 1.0f;
			float attack = 1.0f;
			float defense = 0.0f;
			float exp = 0.0f;
			float moveSpeed = 2.0f;
			float radius = 0.4f;              // 省略時は scale × 0.5
			float sightRange = 6.0f;
			float attackCooldown = 1.2f;      // 省略時 1.2
			float staggerTime = 0.4f;         // 省略時 0.4
			bool  unflinching = false;        // 予備動作と攻撃のあとの隙の間、ダメージ 0 の攻撃ではひるまない(09 §16.3.1)
			std::string shape = "Sphere";     // Sphere / Box
			float scale = 0.8f;
			std::vector<EnemyAttackDef> attacks;   // 攻撃(読み込んだあとは必ず 1 つ以上、MAX_ENEMY_ATTACK_COUNT 以下)
			EnemyFx fx;                       // エフェクト(省略可。08 §4)
			EnemyModelDef model;              // モデル(省略可。省略時は箱。03 §5.2)

			/** 見た目の頭の高さ [m](文字を出す高さの基準)。model.height があればそれ、無ければ scale */
			float GetHeadHeight() const { return (model.height > 0.0f) ? model.height : scale; }
		};


		/**
		 * Enemy.json の読み込み結果。読み込んだあとは変更しない値として共有する。
		 */
		struct EnemyTable
		{
			std::vector<EnemyDef> enemies;

			/** id で引く。無ければ nullptr */
			const EnemyDef* Find(const std::string& id) const
			{
				for (const auto& enemy : enemies) {
					if (enemy.id == id) { return &enemy; }
				}
				return nullptr;
			}
		};


		/**
		 * Enemy.json を読んで検証する。成功したら true。失敗したら false を返し、error に
		 * 「パス: 項目: 理由」を日本語で入れる。検証: enemies が配列 / id が一意で空でない /
		 * id・name・attribute(7 属性のどれか)・hp・attack・defense・exp・moveSpeed・sightRange・shape・scale は必須 /
		 * hp・moveSpeed・scale・radius は 0 より大きい / shape は Sphere か Box。
		 * attackRange・windup・attackCooldown・staggerTime・recovery・radius は省略できる(既定値は EnemyDef のコメント)。recovery は 0 以上。
		 * fx は省略できる。あれば hit・guard・defeat・windup・attack だけで(知らない項目名はエラー)、各項目は file(空でない文字列)と
		 * lifetime(0 より大きい数)が必須。windup の lifetime は、その敵の windup 以上でなければエラー。
		 * attacks は省略できる 1〜4 個の配列(項目は 03 §5.3)。書いたら、attackRange・windup・recovery・fx.windup・fx.attack・
		 * model.anims.attack は書けない。省略したら、それらの項目から円の攻撃を 1 つ作る。unflinching は省略できる真偽値。
		 * model は省略できる。あればオブジェクトで、file・albedo(空でない文字列)と anims(オブジェクト)が必須、
		 * metallicRoughness・normal は省略できる文字列、emissive は省略できる空でない文字列、
		 * tint(0〜1)・height(0 より大きい)・emissiveScale(0 以上)は省略できる数値。anims は idle・move(空でない文字列)が必須、attack は省略できる。
		 * pattern は model の中の省略できる項目で、あればオブジェクトで color(数値 3 つ、各 0〜1)・strength(0〜1)・
		 * cellSize(0 より大きい)・radius(0 より大きく 0.5 以下)・softness(0〜0.25)・flow(数値 3 つ)が全部必須。
		 * model・anims・pattern の中の知らない項目名はエラー。ファイルがあるかは調べない。
		 */
		bool LoadEnemyTable(const std::string& path, EnemyTable& out, std::string& error);
	}
}
