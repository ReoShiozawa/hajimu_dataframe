# hajimu_dataframe

Tabular data for Hajimu · [v0.5.0](https://github.com/ReoShiozawa/hajimu_dataframe/releases/tag/v0.5.0) · [API](#api) · [技術資料](docs/usage.md) · [変更履歴](CHANGELOG.md)

行を配列として保持し、CSVの読み書き、結合、欠損値の処理、集計を行います。列番号は0から始まります。

v0.4.0: [結果表/from_query、列計算・抽出、型変換、集計、SQLite、CSV分割読込 / Named frames and streaming](docs/usage.md)。
query_info の第3要素は変更数です。SELECT で 0 でも取得した行は保持します。

v0.4.0: [日付変換、日付型情報、日付加算・差分 / Calendar dates](docs/usage.md)。

## 導入

[はじむ](https://github.com/ReoShiozawa/hajimu) v1.5.2 と最新の署名付き公式レジストリで確認しています。対象は macOS arm64、Ubuntu 24.04 x64、Windows x64 です。

```sh
# 新しいディレクトリでのみ初期化
hajimu pkg init
hajimu pkg add hajimu_dataframe
hajimu pkg audit
```

既存プロジェクトは初期化せず、更新時は `hajimu pkg update hajimu_dataframe` を実行します。名前が見つからない場合は[公式一覧の更新と実行環境の準備](https://github.com/ReoShiozawa/hajimu/blob/main/docs/PACKAGE_MANAGEMENT_V2.md)を確認してください。

v0.4.0は SQLite 3 に依存します。ビルドには sqlite3.h とリンク用ライブラリ、動的リンク時は実行環境にも SQLite 3 が必要です。

## 最初のプログラム

CSVの先頭行もデータとして扱います。ヘッダーを除外してから数値化してください。結合キーの数値と文字列は別物です。

[examples/quickstart.jp](examples/quickstart.jp) をプロジェクト直下で `hajimu quickstart.jp` として実行します。

```jp
取り込む "hajimu_dataframe" として P
変数 rows = [["東京","12"],["大阪","3"],["東京","5"]]
変数 sales = P["数値化"](rows, 1)
変数 totals = P["分類合計"](sales, 0, 1)
表示(P["抽出"](totals, 1, ">", 10)[0][1])
```

出力例：

```text
17
```

## API

日本語名と英語名は同じ関数です。引数の順序も共通です。

| 日本語 | 英語と引数 |
|---|---|
| `内部結合` | `inner_join(left, right, leftCol, rightCol)` |
| `左結合` | `left_join(left, right, leftCol, rightCol)` |
| `ピボット` | `pivot_sum(rows, rowCol, colCol, valueCol)` |
| `欠損補完` | `fill_missing(rows, col, replacement)` |
| `欠損除去` | `drop_missing(rows, col)` |
| `列` | `column(rows, col)` |
| `分類合計` | `group_sum(rows, keyCol, valueCol)` |
| `列選択` | `select(rows, columns)` |
| `抽出` | `filter(rows, col, op, value)` |
| `並替` | `sort(rows, col, descending)` |
| `数値化` | `numeric(rows, col)` |
| `統計` | `describe(rows, col)` |
| `CSV読込` | `read_csv(path)` |
| `CSV保存` | `write_csv(rows, path)` |
| `エラー` | `last_error()` |

失敗時は次の操作の前に `P["エラー"]()` を確認してください。通常の戻り値が偽、空配列、0の場合と区別できます。制限とデータ形式は[技術資料](docs/usage.md)を参照してください。

## 開発とテスト

C++17、make、Python 3を使います。リポジトリ直下で実行してください。

```sh
make test HAJIMU=/path/to/nihongo
```

修正PRには、変更前に失敗して変更後に成功する最小の例を添えてください。[不具合報告](https://github.com/ReoShiozawa/hajimu_dataframe/issues/new)にはOS、はじむとパッケージの版、期待結果、実際の出力を記載し、認証情報や個人データは除いてください。

## ライセンス
[MIT License](LICENSE) © 2026 Reo Shiozawa。
[第三者の権利表示と再配布条件](THIRD_PARTY_NOTICES.txt)も参照してください。

[表計算向けの明示的な文字列CSV出力](docs/usage.md#表計算ソフト向けに文字列セルを明示する)も利用できます。

CSV/TSVを分割して取り込み、行番号と単位を保って必要な列だけを更新する [型付き列 API](docs/usage.md#大きな表を列ごとに更新する候補-api) も提供します。
