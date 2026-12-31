# hajimu_dataframe の仕様と使用例

`エラー情報 / error_info()` はエラーがなければ `[]`、あれば
`["hajimu_dataframe", 種別, コード, 説明]` を返します。種別は "operation"、個別コードのない場合は空文字列です。
通常のAPIを次に呼び出す前に取得してください。`last_error()` と同様、照会だけではエラーは消えません。

[READMEに戻る](../README.md)

## 日付 / Calendar dates

型変換 / cast(t,column,"date") または "日付" で実在する日付を YYYY-MM-DD に正規化します。
既存の文字列 API と互換性を保つため、日付は専用のランタイム型ではなく ISO 文字列として保持します。
通常の型情報は string のままです。日付型情報 / date_schema(t) は有効な日付文字列を date と推論します。
有効な日付とそれ以外の文字列が混在すると mixed、全件 null なら null。空文字は日付ではありません。

Use strict YYYY-MM-DD or YYYY/MM/DD, Gregorian years 0001..9999. Null propagates.
Invalid dates, timestamps, empty strings and out-of-range results fail. No timezone conversion.
Normalize before filtering or sorting: ISO strings sort chronologically. SQLite stores them as TEXT.
The following operations append a new column without modifying input. Names must be unique.

|日本語|English|結果 / Result|
|---|---|---|
|日付要素|date_part(t,newName,column,part)|年/year, 月/month, 日/day, 曜日/weekday (Monday=1, Sunday=7)|
|日付加算|date_add(t,newName,column,days)|整数日を加減 / shift by signed whole days|
|日付差|date_diff(t,newName,endColumn,startColumn)|終了日から開始日を引いた日数 / end minus start|

```jp
取り込む "./hajimu_dataframe.hjp" として D
変数 dates = D["型変換"]([["開始"],["2024/02/28"]],"開始","日付")
変数 shifted = D["date_add"](dates,"終了","開始",1)
表示(shifted[1][1])
表示(D["日付差"](shifted,"日数","終了","開始")[1][2])
```

## 見出し付き表 / Named frames

### DB結果・計算・抽出 / Query results and expressions

結果表 / from_query(info) は sqlite/postgres の query_info が返す
`[列名配列, 行配列, 変更数]` を受け取ります。第3要素は変更数であり、取得行数ではありません。
SELECT の変更数が 0 でも、全行を保持します。取得行数は `len(t)-1` です。
The third field is a nonnegative integer affected-row count, independent of the returned rows.
The adapter copies scalar values including null without coercion. An empty result with columns
returns the header alone. Use SQL aliases for duplicate or unnamed columns; row widths must match.

```jp
取り込む "./hajimu_dataframe.hjp" として D
変数 t = D["結果表"]([["x","y"],[[1,10],[2,13]],0])
変数 z = D["compute_column"](t,"積","x","*","y")
表示(D["名前抽出"](z,"積",">",10)[1][2])
```

計算列 / compute_column(t,newName,leftName,op,right) は数値列または数値定数との四則演算。
Append a new column with +, -, * or /. A string right operand names a column; a number is a constant.
Null propagates. Division by zero and nonfinite results fail. 名前抽出 / filter_named(t,name,op,value)
preserves headers and row order. Use ==, !=, <, <=, >, >= with matching types. Null cells are skipped
except when testing == or != against null. 元表は変更しません。

### CSV分割 / Streaming CSV

CSV開く / open_csv(path) で見出しを読み、CSV分割読込 / read_csv_chunk(handle,n) を繰り返します。
各回に見出しが付き、見出しのみなら終了。途中終了・失敗時も CSV閉じる / close_csv(handle) が必要です。
Read up to n complete records per call (1..1000000), retaining quoted newlines. Each call allows
32 MiB of new input and one million output cells including the header. Values remain strings.
Close even after errors; do not resume a failed stream. Maximum 64 open readers per thread.

### 列操作 / Column operations

先頭行は空でない一意な文字列の列名。従来の番号 API は先頭行もデータとして扱います。
The new functions require a unique, nonempty string header, including for empty datasets.
Legacy numeric-index APIs still treat the first row as data. Limit: 1,000,000 cells including headers.

|日本語|English|結果 / Result|
|---|---|---|
|列名|columns(t)|見出し / header|
|型情報|schema(t)|列ごとの [name,type,nullCount] / one per column, type: number, bool, string, mixed or null|
|名前列|named_column(t,name)|見出しなしの列 / vector without header|
|名前選択|select_names(t,names)|見出し付き / reordered frame with header|
|行列化|to_matrix(t,names)|見出しなし / rows without header, no implicit conversion|
|型変換|cast(t,name,type)|変換後の表 / new frame, number from numeric strings or numbers, string from scalars, bool from true/false, 真/偽 or 1/0|
|集計|aggregate(t,keys,specs)|見出し付き集計 / grouped frame in first-seen order|
|SQLite保存|write_sqlite(t,path,table)|新規テーブルのみ / true on transactional creation|
|SQLite読込|read_sqlite(path,table)|読取専用 / read-only table or view, no guaranteed row order|

```jp
取り込む "./hajimu_dataframe.hjp" として D
変数 t = D["型変換"]([["店","額"],["A","3"],["A","7"]],"額","number")
変数 totals = D["aggregate"](t,["店"],[["額","sum","合計"],["額","mean","平均"]])
表示(totals[1][1])
表示(D["to_matrix"](t,["額"])[0][0])
```

集計指定は [列名,演算,出力名]。空キー配列で全行をまとめます。null は集計対象外で、空文字は値です。
Each spec is [column,operation,unique output name]. Keys are typed, including null. Use [] for a single group.
No rows means header only. count counts non-null values of any type; sum, mean, min and max
require numbers and return null for all-null groups. Cast preserves null. CSV blanks are strings:
clean them before numeric conversion (legacy drop_missing also works with a nonempty header).

SQLite 3 のヘッダー・ライブラリが必要です。既存テーブルには追記・上書きしません。
Build with SQLite 3 development files (-lsqlite3). Names are quoted identifiers, not SQL.
Values are bound as TEXT, REAL, BOOLEAN (0/1) or NULL. Mixed non-null types in one column
are rejected on write. SQLite column names must also be unique ignoring ASCII case.
A failed transaction can leave an empty DB file. Reads reject BLOB, integers outside
±(2^53-1), invalid UTF-8, embedded NUL and more than 32 MiB of text. Use trusted local files.
失敗時は直後に エラー / last_error を確認してください。 Errors return null.

## 従来の API / Legacy API

表は同じ列数の二次元配列、列番号は0始まり。列/column(表,列)、列選択/select(表,列番号配列)、抽出/filter(表,列,比較記号,値)、並替/sort(表,列,降順フラグ)、分類合計/group_sum(表,文字列キー列,数値列)、統計/describe(表,数値列)は[件数,合計,平均,最小,最大]。CSV読込/read_csv(path) はヘッダーを含め全セルを文字列で保持。CSV保存/write_csv(表,path) はUTF-8で置換。数値化/numeric(表,列) で変換。CSVは32MiB・100万セルまで。表計算ソフトで開く際は数式として解釈される外部入力に注意してください。

- 内部結合/inner_join と 左結合/left_join は (左表,右表,左キー列,右キー列)。型が異なるキーとnullはマッチしない。重複は全組合せ、右キー列を除いて結合。両表とも1行以上必要。
- 欠損補完/fill_missing(表,列,値)、欠損除去/drop_missing(表,列) はnullと空文字が対象。
- ピボット/pivot_sum(表,行キー列,列キー列,数値列) は文字列キーを昇順で配置し、見出し付き表を返す。値がない組はnull。結合とピボットの出力上限は100万セル。

CSVの上限は保存・読込で共通です。UTF-8以外の入力と0列の行はエラーにし、保存失敗時は既存ファイルを維持します。空の表 `[]` と空文字を含む行 `[[""]]` は使用できます。

### 表計算ソフト向けに文字列セルを明示する

`表計算用CSV / write_csv_spreadsheet(表, path)` は通常のCSV保存とは異なり、
空でない**文字列セル全て**にASCIIアポストロフィを前置してから引用・エスケープします。
文字列 "=1+1" や外部入力の全角記号、先頭タブなどの危険な接頭辞を個別判定せず、
文字としてインポートするための明示的な出力です。Hajimuの数値セルは負数も含めて
通常どおり書き出されます。ヘッダの文字列にも接頭辞を付けます。

これはデータ交換用の可逆なCSVではありません。受け側のインポーターによって
アポストロフィ自体が見えることがあります。すべての表計算ソフトや再保存後の安全性を
保証するものではなく、不明な入力のCSVは文字列として取り込んでください。
元のデータを保持する既存 `write_csv` の挙動は変わりません。
