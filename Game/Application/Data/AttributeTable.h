#pragma once
#include <cstdint>
#include <string>


namespace app
{
	namespace md
	{
		/**
		 * 属性(01 §3.1)。敵は 7 種類のどれか、魔法は None 以外の 6 種類、物理攻撃は None の攻撃として扱う。
		 */
		enum class Attribute : uint8_t
		{
			None,
			Fire,
			Wind,
			Ice,
			Thunder,
			Light,
			Dark,
		};

		/** 属性の数(None を含む) */
		static constexpr int32_t ATTRIBUTE_COUNT = 7;

		/** 属性 ID の文字列("None" / "Fire" / "Wind" / "Ice" / "Thunder" / "Light" / "Dark") */
		const char* AttributeToString(const Attribute attribute);

		/** 属性 ID の文字列から属性を得る。知らない文字列なら false(attribute は変えない) */
		bool ParseAttribute(const std::string& text, Attribute& attribute);


		/**
		 * Attribute.json の読み込み結果(03 §4)。読み込んだあとは変更しない値として共有する。
		 * effective[敵の属性][攻撃の属性] が true なら、その攻撃はその敵にダメージが通る。
		 */
		struct AttributeTable
		{
			bool  effective[ATTRIBUTE_COUNT][ATTRIBUTE_COUNT] = {};
			float colors[ATTRIBUTE_COUNT][3] = {};   // 表示色(r, g, b。0〜1)
		};


		/**
		 * Attribute.json を読んで検証する。成功したら true。失敗したら false を返し、error に「パス: 項目: 理由」を入れる。
		 * 検証: effective と colors が必須で、どちらも 7 属性すべてのキーがある(足りなければエラー。知らないキーもエラー)/
		 * effective の各値は属性 ID の文字列の配列(知らない属性 ID・同じ属性の重複はエラー。空配列は可)/
		 * colors の各値は数値 3 つで 0〜1 の範囲 / トップレベルの知らない項目名はエラー。
		 */
		bool LoadAttributeTable(const std::string& path, AttributeTable& out, std::string& error);
	}
}
