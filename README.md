# ロンゲスト・ジャーニー シリーズ 日本語化プロジェクト

「ザ・ロンゲスト・ジャーニー」と、その物語を受け継ぐ「ドリームフォール」シリーズを日本語で遊べるようにする、非公式のファンメイド日本語化プロジェクトです。
開発元・販売元とは関係ありません。

- サイト（作品の紹介・入れ方）: https://higesho.github.io/longestjourney-ja/
- ダウンロード: [リリース](https://github.com/higesho/longestjourney-ja/releases)

## 作品一覧

| 作品 | 状態 | ダウンロード |
|---|---|---|
| [ザ・ロンゲスト・ジャーニー](https://higesho.github.io/longestjourney-ja/longestjourney/)（The Longest Journey） | 公開中 | [TheLongestJourney_JP.zip](https://github.com/higesho/longestjourney-ja/releases/tag/tlj-v1.0) |
| [ドリームフォール](https://higesho.github.io/longestjourney-ja/dreamfall/)（Dreamfall: The Longest Journey） | 公開中 | [Dreamfall_JP.zip](https://github.com/higesho/longestjourney-ja/releases/tag/dreamfall-v1.1) |
| [ドリームフォール チャプターズ](https://higesho.github.io/longestjourney-ja/chapters/)（Dreamfall Chapters） | 公開中 | [DreamfallChapters_JP.zip](https://github.com/higesho/longestjourney-ja/releases/tag/chapters-v1.0) |

入れ方と外し方は、サイトをご覧ください。
パッチは、ゲームのファイルを書き換えません。配布物には原作のプログラムやデータは入っていません。

## ソース

`src/longestjourney/` は、第 1 作の日本語化 DLL（`winmm.dll`）のソースです。Visual Studio 2022 の `build.bat` でビルドします。訳文とフォントは入っていません。

`src/dreamfall/` は、日本語化 DLL（`dinput8.dll`）のソースです。Visual Studio 2022 の `build.bat` でビルドします。訳文（`text.tsv`）とフォントは入っていないので、ビルドしただけの DLL では日本語になりません。

`src/chapters/` は、「チャプターズ」の日本語化 DLL（`version.dll`）のソースです。C# の部分（`managed/`）のビルドには、ゲームに付属する Managed フォルダの DLL が要ります。訳文は入っていません。

どの DLL も、プログラムの中の位置を固定値で持ちません。「ドリームフォール」は起動時にパターン（`sigs.h`）で、ほかの二作は関数の名前で探します。

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## クレジット・権利

- The Longest Journey・Dreamfall: The Longest Journey・Dreamfall Chapters の権利は原作の権利者にあります。ゲームの画像・文章の権利は原作の権利者にあります。
- 文字の表示には、BIZ UDPゴシックと BIZ UD明朝（SIL Open Font License 1.1）を使っています（「ザ・ロンゲスト・ジャーニー」と「ドリームフォール」）。
- 「ザ・ロンゲスト・ジャーニー」の手書きの文字には、Klee One（SIL Open Font License 1.1）を使っています。
- 「チャプターズ」の DLL は MinHook（BSD 2-Clause License）を使っています。
