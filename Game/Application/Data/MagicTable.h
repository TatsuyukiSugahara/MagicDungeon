#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "FxDef.h"


namespace app
{
	namespace md
	{
		/**
		 * 魔法の形(03 §2、01 §2.2)
		 */
		enum class MagicShape
		{
			Projectile,   // 向いている方向へ弾が直進し、最初に当たった敵 1 体で消える。壁でも消える
			Cone,         // 前方の扇形に一瞬だけ判定を出す
			Nova,         // 自分を中心とした円に一瞬だけ判定を出す
			Beam,         // 前へ伸びる長方形に一瞬だけ判定を出す。壁で止まり、敵は貫く(14 §3.2)
		};


		/** 部屋のあちこちへ散らして出す演出(14 §5.1)。場所は撃つたびに選び、壁の中と、壁の向こうには出さない */
		struct MagicScatter
		{
			FxDef   fx;
			int32_t count    = 0;
			float   start    = 0.0f;   // 放ってから出し始めるまで [秒]
			float   duration = 0.0f;   // 出し終わるまでの長さ [秒]
			float   reach    = 0.0f;   // 散らす範囲の半径 [m]

			bool IsSet() const { return fx.IsSet() && count > 0; }
		};


		/** 魔法のエフェクトの割り当て(03 §2.1)。cast は全形、body は Projectile、hit は Projectile / Beam(光線の先)、area は Cone / Nova / Beam、charge は詠唱のある魔法 */
		struct MagicFx
		{
			FxDef cast;
			FxDef body;
			FxDef hit;
			FxDef area;
			FxDef charge;   // 唱えている間、足元に出す(14)
			FxDef target;   // 当たった敵ごとに、足元へ出す(14 §5.1)
			MagicScatter scatter;   // 部屋のあちこちへ、撃つたびに違う場所へ出す(14 §5.1)
		};


		/** 魔法の音のファイル(03 §2.3、14 §5.4)。空なら鳴らさない。charge は詠唱のある魔法、cast は全形、hit は Projectile */
		struct MagicSound
		{
			std::string charge;   // 唱えている間
			std::string cast;     // 放ったとき
			std::string hit;      // 弾が消えたとき
		};


		/** 魔法が壁に残す痕(03 §2.2、07 §11)。texture が空なら「指定なし」(痕を残さない) */
		struct MagicMark
		{
			std::string texture;
			float       size     = 0.0f;   // 1 辺の長さ [m]
			float       lifetime = 0.0f;   // 残る時間 [秒](消えていく時間を含む)
			float       delay    = 0.0f;   // Cone だけ: 演出が射程の端に届くまでの時間 [秒]

			bool IsSet() const { return !texture.empty(); }
		};


		/**
		 * 魔法 1 種類の定義(03 §2)。ECS・UI・描画に依存しない。
		 * 使わない項目は 0 のまま(Projectile は speed / range / radius、Cone は range / angle、Nova は range、Beam は range / width だけ使う)。
		 */
		struct MagicDef
		{
			std::string id;
			std::string name;
			std::string attribute;   // Fire / Wind / Ice / Thunder / Light / Dark(None は不可)
			MagicShape  shape = MagicShape::Projectile;
			int32_t level = 1;       // 段階(1〜3。3 が極大魔法。14)
			float castTime = 0.0f;   // 唱え始めてから放つまで [秒]。0 なら押した瞬間に出る(14 §3.1)
			float power = 0.0f;
			float mpCost = 0.0f;
			float cooldown = 0.0f;
			float speed = 0.0f;      // Projectile: m/秒
			float range = 0.0f;      // Projectile: 射程 / Cone: 扇の半径 / Nova: 円の半径 / Beam: 長さ [m]
			float radius = 0.0f;     // Projectile: 弾の当たり半径 [m]
			float angle = 0.0f;      // Cone: 扇の全幅 [度]
			float width = 0.0f;      // Beam: 全幅 [m]
			float blast = 0.0f;      // Projectile: 爆発の半径 [m]。0 なら爆発せず、当たった 1 体だけ(14 §3.2)
			MagicFx fx;              // エフェクト(省略可。03 §2.1)
			MagicMark mark;          // 壁に残す痕(省略可。03 §2.2)
			MagicSound sound;        // 音(省略可。03 §2.3)
		};


		/** 属性の数(None を除く)と段階の数。魔法は 1 つの組み合わせに 1 つ(14) */
		static constexpr int32_t MAGIC_ATTRIBUTE_COUNT = 6;
		static constexpr int32_t MAGIC_LEVEL_COUNT     = 3;

		/** 魔法のマスの数。魔法メニューの所持欄と、アイコンのアトラスが同じ並びを使う(列 = 属性、行 = 段階) */
		static constexpr int32_t MAGIC_CELL_COUNT = MAGIC_ATTRIBUTE_COUNT * MAGIC_LEVEL_COUNT;

		/** 列の並び(属性の ID) */
		static constexpr const char* MAGIC_ATTRIBUTES[MAGIC_ATTRIBUTE_COUNT] = { "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };


		/** 魔法のマスの番号(行 × 列数 + 列)。属性が表に無ければ -1(読み込みで弾くので、普通は起きない) */
		inline int32_t GetMagicCell(const MagicDef& def)
		{
			for (int32_t i = 0; i < MAGIC_ATTRIBUTE_COUNT; ++i) {
				if (def.attribute == MAGIC_ATTRIBUTES[i]) { return (def.level - 1) * MAGIC_ATTRIBUTE_COUNT + i; }
			}
			return -1;
		}


		/**
		 * Magic.json の読み込み結果。読み込んだあとは変更しない値として共有する。
		 * 魔法は「表の中の添字(int32_t)」で指す(所持・スロット・弾・ログに使う)。
		 */
		struct MagicTable
		{
			std::vector<MagicDef> magics;

			/** マスの番号(GetMagicCell)で引いて添字を返す(Magic.json の並び順に頼らない。14 §3.4)。無ければ -1 */
			int32_t FindByCell(const int32_t cell) const
			{
				for (uint32_t i = 0; i < static_cast<uint32_t>(magics.size()); ++i) {
					if (cell >= 0 && GetMagicCell(magics[i]) == cell) { return static_cast<int32_t>(i); }
				}
				return -1;
			}

			/** id で引いて添字を返す。無ければ -1 */
			int32_t IndexOf(const std::string& id) const
			{
				for (uint32_t i = 0; i < static_cast<uint32_t>(magics.size()); ++i) {
					if (magics[i].id == id) { return static_cast<int32_t>(i); }
				}
				return -1;
			}
		};


		/**
		 * Magic.json を読んで検証する。成功したら true。失敗したら false を返し、error に「パス: 項目: 理由」を入れる。
		 * 検証: magics が配列 / id が空でなく一意 / id・name・attribute・shape・power・mpCost・cooldown は必須 /
		 * attribute は Fire・Wind・Ice・Thunder・Light・Dark のどれか(None は不可)/ shape は Projectile・Cone・Nova /
		 * 形ごとの必須項目(Projectile: speed・range・radius、Cone: range・angle、Nova: range)/
		 * power は 0 より大きい、mpCost・cooldown は 0 以上、speed・range・radius・angle は 0 より大きい /
		 * fx は省略可。あれば、形に使える項目(Projectile: cast・body・hit、Cone / Nova: cast・area)だけで、知らない項目名・使えない項目はエラー。
		 * 各項目は file(空でない文字列)と lifetime(0 より大きい数)が必須。body は file だけで、lifetime を書いたらエラー /
		 * mark は省略可(Nova では使えない)。あれば texture(空でない文字列)と size・lifetime(0 より大きい数)が必須。delay(0 以上)は Cone だけ /
		 * sound は省略可。あれば charge(castTime が 0 より大きい魔法だけ)・cast・hit(Projectile だけ)のどれかで、空でない文字列 /
		 * 知らない項目名はエラー(綴りの間違いを黙って無視しない)。形に使わない項目を書いてもエラーにはしない(無視する)。
		 */
		bool LoadMagicTable(const std::string& path, MagicTable& out, std::string& error);
	}
}
