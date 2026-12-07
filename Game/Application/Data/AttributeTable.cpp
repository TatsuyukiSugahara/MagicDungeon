#include "stdafx.h"
#include "AttributeTable.h"
#include "Util/SimpleJson.h"
#include <cstddef>


namespace app
{
	namespace md
	{
		namespace
		{
			using aq::util::JsonParser;
			using aq::util::JsonValue;

			static const char* const ATTRIBUTE_NAMES[ATTRIBUTE_COUNT] = { "None", "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };

			/** error を「パス: 項目: 理由」の形で埋めて false を返す */
			bool Fail(const std::string& path, const std::string& item, const std::string& reason, std::string& error)
			{
				error = path + ": " + item + ": " + reason;
				return false;
			}


			/** obj の項目名がすべて属性 ID であること(知らないキーはエラー)。section は "effective" / "colors" */
			bool CheckAttributeKeys(const JsonValue& obj, const std::string& path, const std::string& section, std::string& error)
			{
				for (const auto& kv : obj.GetObject())
				{
					Attribute a = Attribute::None;
					if (!ParseAttribute(kv.first, a)) { return Fail(path, section + "." + kv.first, "知らない属性 ID です", error); }
				}
				return true;
			}


			bool ReadEffective(const JsonValue& section, const std::string& path, AttributeTable& table, std::string& error)
			{
				if (!CheckAttributeKeys(section, path, "effective", error)) { return false; }
				for (int32_t e = 0; e < ATTRIBUTE_COUNT; ++e)
				{
					const std::string item = std::string("effective.") + ATTRIBUTE_NAMES[e];
					if (!section.Contains(ATTRIBUTE_NAMES[e])) { return Fail(path, item, "項目がありません", error); }
					const JsonValue& list = section[ATTRIBUTE_NAMES[e]];
					if (!list.IsArray()) { return Fail(path, item, "配列ではありません", error); }
					for (uint32_t i = 0; i < list.Size(); ++i)
					{
						const std::string elem = item + "[" + std::to_string(i) + "]";
						if (!list[i].IsString()) { return Fail(path, elem, "文字列ではありません", error); }
						Attribute a = Attribute::None;
						if (!ParseAttribute(list[i].AsString(), a)) { return Fail(path, elem, "知らない属性 ID '" + list[i].AsString() + "' です", error); }
						bool& flag = table.effective[e][static_cast<int32_t>(a)];
						if (flag) { return Fail(path, elem, "属性 '" + list[i].AsString() + "' が重複しています", error); }
						flag = true;
					}
				}
				return true;
			}


			bool ReadColors(const JsonValue& section, const std::string& path, AttributeTable& table, std::string& error)
			{
				if (!CheckAttributeKeys(section, path, "colors", error)) { return false; }
				for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a)
				{
					const std::string item = std::string("colors.") + ATTRIBUTE_NAMES[a];
					if (!section.Contains(ATTRIBUTE_NAMES[a])) { return Fail(path, item, "項目がありません", error); }
					const JsonValue& rgb = section[ATTRIBUTE_NAMES[a]];
					if (!rgb.IsArray()) { return Fail(path, item, "配列ではありません", error); }
					if (rgb.Size() != 3) { return Fail(path, item, "数値 3 つ(r, g, b)ではありません", error); }
					for (uint32_t i = 0; i < 3; ++i)
					{
						const std::string elem = item + "[" + std::to_string(i) + "]";
						if (!rgb[i].IsNumber()) { return Fail(path, elem, "数値ではありません", error); }
						const float v = rgb[i].AsFloat();
						if (!(v >= 0.0f && v <= 1.0f)) { return Fail(path, elem, "0〜1 の範囲ではありません", error); }
						table.colors[a][i] = v;
					}
				}
				return true;
			}
		}


		const char* AttributeToString(const Attribute attribute)
		{
			const int32_t i = static_cast<int32_t>(attribute);
			if (i < 0 || i >= ATTRIBUTE_COUNT) { return "None"; }
			return ATTRIBUTE_NAMES[i];
		}


		bool ParseAttribute(const std::string& text, Attribute& attribute)
		{
			for (int32_t i = 0; i < ATTRIBUTE_COUNT; ++i)
			{
				if (text == ATTRIBUTE_NAMES[i])
				{
					attribute = static_cast<Attribute>(i);
					return true;
				}
			}
			return false;
		}


		bool LoadAttributeTable(const std::string& path, AttributeTable& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }
			for (const auto& kv : root.GetObject())
			{
				if (kv.first != "effective" && kv.first != "colors") { return Fail(path, kv.first, "知らない項目名です", error); }
			}
			if (!root.Contains("effective")) { return Fail(path, "effective", "項目がありません", error); }
			if (!root["effective"].IsObject()) { return Fail(path, "effective", "オブジェクトではありません", error); }
			if (!root.Contains("colors")) { return Fail(path, "colors", "項目がありません", error); }
			if (!root["colors"].IsObject()) { return Fail(path, "colors", "オブジェクトではありません", error); }

			AttributeTable table;
			if (!ReadEffective(root["effective"], path, table, error)) { return false; }
			if (!ReadColors(root["colors"], path, table, error)) { return false; }

			out = table;
			return true;
		}
	}
}
