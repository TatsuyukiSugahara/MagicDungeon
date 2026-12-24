# MagicDungeon

自作ゲームエンジン aqEngine で作るゲーム「MagicDungeon」(ダンジョンを進むアクション)。エンジンはサブモジュール `Engine/`
([aqEngine](https://github.com/TatsuyukiSugahara/aqEngine))。分離の経緯は `Engine/設計書/リポジトリ分離設計.md` と
`Engine/設計書/ゲーム分離設計.md`。

## 基本方針

- 応答・コメント・コミットメッセージ・設計書は**日本語**。
- **設計書が正本**。ゲーム固有は `Game/Docs/`(まず `README.md`)、エンジンの機構・契約は `Engine/設計書/`
  (索引は `Engine/設計書/README.md`)。推測で設計せず、実コードを読んで書く。同じ内容を 2 つの設計書に書かない。
- Claude の memory(`~/.claude/`)はリポジトリに入れない。別 PC へ引き継ぐ知見は設計書へ書く。
- C++ は **`.h` と `.cpp` を対**で作る(データだけのヘッダに `.cpp` は不要)。整数は `size_t` / `int` ではなく
  `int32_t` / `uint32_t` を使い、範囲が小さいと分かっているメンバ・配列の要素は `uint8_t` / `int8_t` でよい
  (ローカル変数・引数・戻り値には使わない)。
- 既存ファイルの**改行コードと BOM は保持する**(多くは CRLF。エディタ任せで変換しない)。
- **`Engine/` はサブモジュール**。エンジンを直すときは `Engine/` の中で commit・push してから、
  このリポジトリでポインタの更新を 1 コミットにする。**エンジンの修正をゲームのコミットに混ぜない**。
- `git push --force`、ブランチの削除などリモートに影響する操作は、実行前にユーザーへ確認する。

## 構成

| パス | 内容 |
|---|---|
| `Engine/` | aqEngine(サブモジュール)。`Engine/aqEngine/` がソース、`Engine/Editor/` がエディタ |
| `Game/Application/` | ゲームのコード(`app` 名前空間。`GameModule` が AppHost のモジュール) |
| `Game/Assets/` | ゲームのアセット |
| `Game/Docs/` | ゲームの設計書 |
| `Game/Tools/` | アセット生成スクリプト(Python) |
| `Android/AndroidManifest.xml` | Android のマニフェスト(label と package) |

## ビルド・実行の入口

- clone: `git clone --recurse-submodules https://github.com/TatsuyukiSugahara/MagicDungeon.git`(**短いパスへ**。
  深いパスだと CMake のコンパイラ検出が MSBuild のトラッカーで失敗する)。既に clone 済みなら `git submodule update --init --recursive`。
- Windows(MSBuild): `MagicDungeon.sln`。新しい clone では先に NuGet を復元する
  (`msbuild MagicDungeon.sln -t:Restore -p:RestorePackagesConfig=true -p:Configuration=Debug -p:Platform=x64`)。
  Bullet の `.lib` は sln のビルドでできる。実行は `Game`(CWD は `Game/`)。エディタは `Editor_Debug|x64` の `Editor`。
- CMake: ルートの `CMakeLists.txt`(`Engine/cmake/AqEngineBuild.cmake` を include)。Windows で CMake を使う前に、
  上の sln のビルドで Bullet の prebuilt `.lib`(`Engine/ThirdParty/BulletPhysics/lib/`。git 管理外)を作る。
  `cmake --preset windows-vs2026` → `cmake --build build/windows-vs2026 --config Debug --target Game`。
  Mac / iOS / Android は `Engine/Tools/SetupCMake/README.md`。
- アプリ名は `app::RegisterAppModules`(`Game/Application/GameModule.cpp`)で `aq::SetAppName("MagicDungeon")` を呼ぶ。

## スキル(`.claude/skills/`)

エンジンのリポジトリが正本で、ここへはコピーしている(更新はエンジン側から手動でコピーし直す)。`visual-polish` だけはこのリポジトリが正本。

| 作業 | スキル |
|---|---|
| C++ を書く・直す・レビューする | `cpp-gamedev`(規約) |
| まとまった機能の開発 | `aq-dlc`(設計 → レビュー → 承認 → 実装 → テスト → コミット) |
| `.cpp` / `.h` の追加・移動・削除 | `vs-project-files`(ゲームのファイルリストは `Game/GameSources.props`) |
| 見た目・動き・演出を作る、仕上げる | `visual-polish`(参考 → 粗い版 → 撮って直す → 批評 → 仕上げ。撮影の道具つき) |
| コミット | `git-commit`(件名は `<Game|Engine|Build|Chore> 内容`) |

## サブエージェントのモデル

- `model` はタスクの難しさに応じて Claude が選ぶ(定型は `sonnet`、軽作業は `haiku`、難所のみ `opus`)。
- **`fable` は使わない**(`fork` も使わない)。
