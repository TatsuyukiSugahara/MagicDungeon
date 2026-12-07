#pragma once
#include <string>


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
		 * 物理攻撃(03 §3 の melee)
		 */
		struct MeleeDef
		{
			float range = 1.6f;       // 扇の半径 [m]
			float angle = 100.0f;     // 扇の全幅 [度]
			float cooldown = 0.45f;   // 再使用待ち [秒]
		};


		/**
		 * Growth.json の読み込み結果。P2 は base / melee / invincibleTime / radius だけ使う。
		 * 残りの項目(maxLevel・perLevel・expA / expB・table 等)の読み込みと検証は P3 で足す(05)。
		 */
		struct GrowthTable
		{
			PlayerStats6 base;
			MeleeDef     melee;
			float        invincibleTime = 0.8f;   // 被弾後の無敵 [秒]
			float        radius = 0.4f;           // 当たり半径 [m]
		};


		/**
		 * Growth.json を読む。成功したら true。失敗したら false を返し、error に「パス: 項目: 理由」を入れる。
		 * P2 の検証: base(6 ステータスすべて)・melee(range / angle / cooldown すべて)・invincibleTime・radius が必須で、
		 * maxHp・radius・melee.range・melee.angle は 0 より大きく、melee.cooldown は 0 以上。
		 * それ以外の項目は P2 では読まず、知らない項目名もエラーにしない(P3 で厳しくする)。
		 */
		bool LoadGrowthTable(const std::string& path, GrowthTable& out, std::string& error);
	}
}
