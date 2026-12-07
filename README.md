# MagicDungeon

自作ゲームエンジン [aqEngine](https://github.com/TatsuyukiSugahara/aqEngine) の上で動く、ダンジョンを進むゲームです
(エンジンの動作検証を兼ねています)。エンジンはサブモジュール `Engine/` として取り込んでいます。

## 取得とビルド

```
git clone --recurse-submodules https://github.com/TatsuyukiSugahara/MagicDungeon.git
```

- **短いパスに clone してください**(深いパスだと CMake のコンパイラ検出が失敗します)。
- Windows: `MagicDungeon.sln` を Visual Studio 2026 で開きます。新しい clone では先に NuGet を復元します。
  手順の詳細は [CLAUDE.md](CLAUDE.md) の「ビルド・実行の入口」を参照してください。
- Mac / iOS / Android: [Engine/Tools/SetupCMake/README.md](Engine/Tools/SetupCMake/README.md)。

## 設計書

- ゲーム: [Game/Design/MagicDungeon/README.md](Game/Design/MagicDungeon/README.md)
- エンジン: [Engine/設計書/README.md](Engine/設計書/README.md)

## 注意

- エンジンの Editor 起動オプション `-editor-selftest` は `Assets/Levels/Playground.level.json` を前提とする(AquaDash 用)。MagicDungeon にはこのレベルが無いため、このゲームでは使わない。

## プラットフォーム別の手順

いずれも未確認の環境があります(確認状況はエンジン側の `Engine/設計書/ゲーム分離設計.md` を参照)。

- **UWP**: `MagicDungeon.sln` のコンフィグ `DebugXbox|x64` / `ReleaseXbox|x64` で `GameUWP` をビルドします。
  Visual Studio の「ユニバーサル Windows プラットフォーム開発」(Windows Store 用 C++ ツールセット)が要ります。
  `Game/GameUWP_TemporaryKey.pfx` は git 管理外なので、VS の「パッケージ → 一時的な証明書の作成」で作ります。
  `Package.appxmanifest` の Identity / Publisher は Partner Center 登録に合わせて書き換えます。
- **Mac / iOS**: `cmake --preset macos-ninja-metal-debug`(iOS は `ios-xcode-debug` など)。環境の作り方は
  [Engine/Tools/SetupCMake/README.md](Engine/Tools/SetupCMake/README.md)。
- **Android**: `cmake --preset android-arm64-debug` で `libGame.so` を作り、
  `powershell -ExecutionPolicy Bypass -File Engine\Tools\PackageApk\package_apk.ps1` で APK にします
  (マニフェストはこのリポジトリの `Android/AndroidManifest.xml`)。
