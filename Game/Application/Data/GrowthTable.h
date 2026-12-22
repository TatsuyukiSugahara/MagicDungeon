#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "FxDef.h"


namespace app
{
	namespace md
	{
		/**
		 * 主人公のステータス 6 種(03 §3)
		 */
		struct PlayerStats6
		{
			float maxHp = 1.0f;
			float maxMp = 0.0f;
			float attack = 0.0f;
			float magic = 0.0f;
			float defense = 0.0f;
			float moveSpeed = 5.0f;
		};


		/**
		 * 物理攻撃のエフェクト(08 §4)。swing: 振りの瞬間。省略したら指定なし(IsSet() が false)
		 */
		struct MeleeFx
		{
			FxDef swing;
		};


		/**
		 * 物理攻撃(03 §3 の melee)
		 */
		struct MeleeDef
		{
			float range = 1.6f;       // 扇の半径 [m]
			float angle = 100.0f;     // 扇の全幅 [度]
			float cooldown = 0.45f;   // 再使用待ち [秒]
			MeleeFx fx;               // エフェクト(省略可。08 §4)
		};


		/**
		 * 回避のエフェクト(12 §3)。step: 回避の間、主人公に付いて動く残像。省略したら指定なし
		 */
		struct DodgeFx
		{
			FxDef step;   // 残像(始めたときに出し、主人公に付いて動く)
			FxDef just;   // ジャスト回避(成立した所に出す)
		};


		/**
		 * 回避(03 §3 の dodge、12 §2.1)。省略した項目は既定値
		 */
		struct DodgeDef
		{
			float distance   = 2.8f;    // 進む距離 [m]
			float duration   = 0.32f;   // 長さ [秒]
			float invincible = 0.25f;   // 始めから無敵の間 [秒](duration 以下)
			float cooldown   = 0.5f;    // 終わってから次の回避までの待ち [秒]
			float justWindow     = 0.2f;   // 始めからこの間に敵の攻撃が出たらジャスト回避 [秒](invincible 以下)
			float justFreeze     = 0.6f;   // ジャスト回避で敵が止まる長さ [秒]
			float justMp         = 8.0f;   // ジャスト回避の MP の回復量
			float justMpInterval = 3.0f;   // MP が回復してから、次に回復できるまで [秒]
			std::string justSound;         // ジャスト回避の音のファイル(省略可)
			DodgeFx fx;                 // エフェクト(省略可)
		};


		/**
		 * 表(`table`)の 1 行(03 §3)。書いたレベルだけ、書いた項目だけが式より優先される。
		 * 項目が書かれていないものは空(std::nullopt)。
		 */
		struct GrowthTableRow
		{
			int32_t   level = 1;
			std::optional<float> nextExp;     // そのレベルから次へ上がるのに要る経験値
			std::optional<float> maxHp;
			std::optional<float> maxMp;
			std::optional<float> attack;
			std::optional<float> magic;
			std::optional<float> defense;
			std::optional<float> moveSpeed;
		};


		/**
		 * Growth.json の読み込み結果(03 §3 の全項目)。読み込んだあとは変更しない値として共有する。
		 */
		struct GrowthTable
		{
			int32_t          maxLevel = 20;
			bool         healOnLevelUp = true;
			float        mpRegenPerSec = 1.0f;
			PlayerStats6 base;                     // レベル 1 の値
			PlayerStats6 perLevel;                 // 式: 1 レベル上がるごとに足す量
			float        expA = 10.0f;             // nextExp(L) = round(expA × L ^ expB)
			float        expB = 1.6f;
			std::vector<GrowthTableRow> table;     // 任意。書いたレベルは式より優先
			MeleeDef     melee;
			DodgeDef     dodge;
			float        invincibleTime = 0.8f;    // 被弾後の無敵 [秒]
			float        radius = 0.4f;            // 当たり半径 [m]
		};


		/**
		 * Growth.json を読んで検証する。成功したら true。失敗したら false を返し、error に「パス: 項目: 理由」を入れる。
		 * 検証は 03 §3 の「読み込みの決まり」のとおり:
		 * - maxLevel / healOnLevelUp / mpRegenPerSec / invincibleTime / radius は必須。maxLevel は 2 以上
		 * - base / perLevel は必須で 6 ステータス(maxHp / maxMp / attack / magic / defense / moveSpeed)すべて。
		 *   知らない項目名はエラー(トップレベルの知らない項目名もエラー。コメントは JSON のコメント機能を使う)
		 * - expA / expB は必須。expA は正
		 * - table は任意。各行の level は 1〜maxLevel の整数で、同じ level の行を 2 つ書いてはいけない。
		 *   level 以外の項目は nextExp / maxHp / maxMp / attack / magic / defense / moveSpeed のどれかで、知らない項目名はエラー
		 * - melee は必須で range / angle / cooldown すべて。maxHp・radius・melee.range・melee.angle は 0 より大きく、melee.cooldown は 0 以上
		 * - melee.fx は任意。あれば swing だけ(知らない項目名はエラー)で、file(空でない文字列)と lifetime(0 より大きい数)が必須
		 * - dodge は任意。あれば distance / duration(0 より大きい)・invincible(0 以上で duration 以下)・cooldown(0 以上)・
		 *   justWindow(0 以上で invincible 以下)・justFreeze / justMp / justMpInterval(0 以上)・justSound(空でない文字列)・fx(step / just)のどれかで、
		 *   書いた項目だけが既定値を置き換える。知らない項目名はエラー
		 * - 計算結果: Lv1〜maxLevel の StatsAtLevel を作り、どのステータスもレベルが上がって下がることがあればエラー。
		 *   NextExp が 1 未満になる Lv(1〜maxLevel − 1)があればエラー
		 * ※ 計算結果の検証は rules::StatsAtLevel / rules::NextExp(Rules/Growth.h)を使ってよい。
		 */
		bool LoadGrowthTable(const std::string& path, GrowthTable& out, std::string& error);
	}
}
