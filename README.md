# hajimu_dataframe 0.3.1

はじむ v1.5.2向け。単一スレッドで使用し、失敗時は直後に「エラー」または last_error() を呼びます。

表は同じ列数の二次元配列、列番号は0始まり。列/column(表,列)、列選択/select(表,列番号配列)、抽出/filter(表,列,比較記号,値)、並替/sort(表,列,降順フラグ)、分類合計/group_sum(表,文字列キー列,数値列)、統計/describe(表,数値列)は[件数,合計,平均,最小,最大]。CSV読込/read_csv(path) はヘッダーを含め全セルを文字列で保持。CSV保存/write_csv(表,path) はUTF-8で置換。数値化/numeric(表,列) で変換。CSVは32MiB・100万セルまで。表計算ソフトで開く際は数式として解釈される外部入力に注意してください。

## 検証

C++17とmakeでビルド。WindowsはMSYS2 UCRT64。はじむ本体を指定して次のコマンドを実行します。

```sh
make
python3 stress.py dataframe /path/to/nihongo
```

[はじむの実行例](example.jp) はローカルの .hjp を読み込みます。公式パッケージ導入後は取り込み先を "hajimu_dataframe" に変更してください。

- 内部結合/inner_join と 左結合/left_join は (左表,右表,左キー列,右キー列)。型が異なるキーとnullはマッチしない。重複は全組合せ、右キー列を除いて結合。両表とも1行以上必要。
- 欠損補完/fill_missing(表,列,値)、欠損除去/drop_missing(表,列) はnullと空文字が対象。
- ピボット/pivot_sum(表,行キー列,列キー列,数値列) は文字列キーを昇順で配置し、見出し付き表を返す。値がない組はnull。結合とピボットの出力上限は100万セル。
