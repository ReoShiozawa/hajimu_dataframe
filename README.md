# hajimu_dataframe 0.3.0

はじむ v1.5.2向け。単一スレッドで使用し、失敗時は直後に「エラー」または last_error() を呼びます。

表は同じ列数の二次元配列、列番号は0始まり。列/column(表,列)、列選択/select(表,列番号配列)、抽出/filter(表,列,比較記号,値)、並替/sort(表,列,降順フラグ)、分類合計/group_sum(表,文字列キー列,数値列)、統計/describe(表,数値列)は[件数,合計,平均,最小,最大]。CSV読込/read_csv(path) はヘッダーを含め全セルを文字列で保持。CSV保存/write_csv(表,path) はUTF-8で置換。数値化/numeric(表,列) で変換。CSVは32MiB・100万セルまで。表計算ソフトで開く際は数式として解釈される外部入力に注意してください。

## 検証

C++17とmakeでビルド。WindowsはMSYS2 UCRT64。はじむ本体を指定して次のコマンドを実行します。

```sh
make
python3 stress.py dataframe /path/to/nihongo
```

[はじむの実行例](example.jp) はローカルの .hjp を読み込みます。公式パッケージ導入後は取り込み先を "hajimu_dataframe" に変更してください。
