#include "stdafx.h"
#include "FxDef.h"


namespace app
{
	namespace md
	{
		namespace
		{
			using aq::util::JsonValue;

			bool ReadRequiredNumber(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsNumber()) { return Fail(path, prefix + key, "数値ではありません", error); }
				out = v[key].AsFloat();
				return true;
			}


			bool ReadRequiredString(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::string& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsString()) { return Fail(path, prefix + key, "文字列ではありません", error); }
				out = v[key].AsString();
				return true;
			}


			/** 必須の数値項目を読み、0 より大きいことを確かめる */
			bool ReadPositive(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!ReadRequiredNumber(v, key, path, prefix, out, error)) { return false; }
				if (out <= 0.0f) { return Fail(path, prefix + key, "0 より大きい数値ではありません", error); }
				return true;
			}
		}


		bool Fail(const std::string& path, const std::string& item, const std::string& reason, std::string& error)
		{
			error = path + ": " + item + ": " + reason;
			return false;
		}


		bool CheckKeys(const JsonValue& obj, const std::vector<std::string>& allowed, const std::string& path, const std::string& prefix, std::string& error)
		{
			for (const auto& kv : obj.GetObject())
			{
				bool known = false;
				for (const std::string& a : allowed) { if (a == kv.first) { known = true; break; } }
				if (!known) { return Fail(path, prefix + kv.first, "知らない項目名です", error); }
			}
			return true;
		}


		bool ReadFxDef(const JsonValue& fx, const char* key, const bool hasLifetime, const std::string& path, const std::string& prefix,
		               FxDef& out, std::string& error)
		{
			const JsonValue& v = fx[key];
			const std::string p = prefix + key + ".";
			if (!v.IsObject()) { return Fail(path, prefix + key, "オブジェクトではありません", error); }

			static const std::vector<std::string> WITH_LIFETIME = { "file", "lifetime" };
			static const std::vector<std::string> FILE_ONLY     = { "file" };
			if (!CheckKeys(v, hasLifetime ? WITH_LIFETIME : FILE_ONLY, path, p, error)) { return false; }

			if (!ReadRequiredString(v, "file", path, p, out.file, error)) { return false; }
			if (out.file.empty()) { return Fail(path, p + "file", "空の文字列です", error); }
			if (hasLifetime) {
				if (!ReadPositive(v, "lifetime", path, p, out.lifetime, error)) { return false; }
			}
			return true;
		}
	}
}
