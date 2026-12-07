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
