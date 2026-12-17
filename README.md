# Solar System Gazer

NASA JPL の軌道要素に基づいて太陽系の惑星配置をリアルタイムで可視化するクロスプラットフォームのデスクトップアプリケーションです。

---

## 機能

### 基本表示
- 8 惑星の 3D 透視投影表示（軌道楕円・天体本体・土星の環）
- 任意の日時（1800〜2050 年）における惑星位置を計算
- ズーム・ドラッグによる自由な視点操作

### 表示オプション（右クリックメニュー）
- 惑星名ラベルの表示／非表示（ズームアウト時は自動間引き）
- 矮小惑星（ケレス・冥王星・ハウメア・マケマケ・エリス）の表示
- 衛星の表示（月・ガリレオ 4 衛星・タイタン）
- **方向固定モード**
  - 前面＝太陽：合・衝イベントの確認に最適
  - 背面＝太陽：夜空に見える惑星配置の確認に最適

### 時間制御
- 日時ピッカーによる任意の時刻設定
- アニメーション再生（1 時間〜10 年 /フレーム）
- コマ送りボタン（|◀ / ▶|、長押しで連続送り）
- 再生範囲末尾（2050 年）でループ

### 天文イベント
- 今日から 2 年間の合・衝・最大離角イベントを自動検出
- イベントリストのダブルクリックで日時・視点を自動設定
- 矮小惑星のイベントも含めることが可能（オプション）

### 情報パネル
天体をクリックすると詳細情報を表示します。
- 太陽からの距離・地球からの距離
- 公転周期・軌道速度
- 直径・密度・自転周期・衛星数・自転方向

### その他
- 中心天体の切り替え（太陽または任意の惑星）
- 視点プリセット（斜め・真上・黄道面）
- 距離スケールバー（AU / 万km 単位）
- ウィンドウ常時最前面オプション
- 各種設定の自動保存・復元

---

## Web 版（Qt for WebAssembly）

デスクトップ版と同じ Qt Widgets アプリを WebAssembly にビルドしたものを GitHub Pages で公開しています：
**https://nanaka5437.github.io/SolarSystemGazer/**

- 機能はデスクトップ版と同じ（「常に最前面に表示」はブラウザでは意味がないためメニューに出ません）
- 設定はブラウザの `localStorage` に保存されます（5 秒ごとに変化があれば書き込み）
- 初回ロードは gzip 後で約 5.5 MB

スレッドを使っていないためシングルスレッド版 Qt でビルドでき、`SharedArrayBuffer`
（＝COOP/COEP ヘッダ）は不要です。

**ビルドに必要なもの**
- Qt 6.11.1 の WebAssembly 版（`wasm_singlethread`）＋同バージョンのホスト Qt
- Emscripten 4.0.7（この Qt がビルドに使ったバージョン。他だと拒否されます）

```bash
source /path/to/emsdk/emsdk_env.sh
/path/to/Qt/6.11.1/wasm_singlethread/bin/qt-cmake -S . -B build-wasm   -DCMAKE_BUILD_TYPE=Release   -DQT_HOST_PATH=/path/to/Qt/6.11.1/gcc_64
cmake --build build-wasm
python -m http.server 8080 --directory build-wasm   # /index.html を開く
```

`.github/workflows/pages.yml` が `master` への push でビルドとデプロイを行います。
公開物は `wasm/make-dist.py` が組み立て、ファイル名に内容ハッシュを付けます
（GitHub Pages が `Cache-Control: max-age=600` を返すため、新しい `index.html`
と古い wasm が混ざるのを防ぐため）。

### 日本語フォント

Qt for WebAssembly は DejaVu しか同梱しておらず CJK が豆腐になるため、
`resources/fonts/NotoSansJP-subset.ttf`（UI で使う約 550 文字だけに絞った
Noto Sans JP Regular・約 115 KB）を埋め込んでいます。日本語の文言を追加したら
再生成してください：

```bash
python -m pip install fonttools
python tools/subset_font.py path/to/NotoSansJP.ttf
```

---

## 動作環境

| プラットフォーム | 動作確認済み環境 |
|---|---|
| Windows 10 / 11（64 bit） | Qt 6.8 + MinGW 64bit |
| Linux x86\_64 | Ubuntu 24.04 / Qt 6.5 以降 |
| Linux ARM64 | Ubuntu 24.04 ARM / Qt 6.5 以降 |

---

## ビルド方法

### 必要なもの
- Qt **6.5 以降**（6.8 以降を推奨）
- CMake 3.22 以降

### Windows（Qt インストーラー + MinGW）

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

> Qt インストーラーで MinGW コンポーネントを含めてインストールし、  
> MinGW の `bin` ディレクトリを PATH に追加しておくと自動検出されます。

配布用バイナリを作成する場合：

```powershell
windeployqt --release build\SolarSystemGazer.exe
```

### Linux（apt + Ninja）

```bash
sudo apt install qt6-base-dev qt6-tools-dev qt6-tools-dev-tools \
                 libgl-dev cmake ninja-build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -GNinja
cmake --build build --parallel
```

---

## 操作方法

| 操作 | 動作 |
|---|---|
| ドラッグ | 視点回転 |
| ホイール | ズーム |
| 左クリック（天体） | 情報パネル表示 |
| 左クリック（空白） | 選択解除 |
| 右クリック | 表示設定メニュー |
| ⚙ ボタン | 視点プリセット・表示設定 |

---

## データ出典

| データ | 出典 |
|---|---|
| 8 惑星の軌道要素 | [NASA JPL Keplerian Elements for Approximate Positions of the Planets](https://ssd.jpl.nasa.gov/planets/approx_pos.html)（Table 1, 1800–2050 AD） |
| 冥王星の軌道要素 | 同上 |
| ケレス・その他矮小惑星 | MPC / JPL Horizons 近似値 |
| 月の軌道要素 | USNO 標準値（J2000.0） |
| ガリレオ衛星・タイタン | JPL / MPC 近似値 |
| 惑星物理データ | [NASA Planetary Fact Sheet](https://nssdc.gsfc.nasa.gov/planetary/factsheet/) |
| 惑星北極方向 | IAU Working Group on Cartographic Coordinates（J2000.0 黄道座標に変換） |
| 衛星数 | 2023–2024 年確定値 |
| Web 版の日本語フォント | [Noto Sans JP](https://fonts.google.com/noto/specimen/Noto+Sans+JP)（SIL Open Font License 1.1、`resources/fonts/OFL.txt`） |

軌道計算の有効期間は **1800〜2050 年**です。範囲外では精度が低下します。

---

## ライセンス

MIT License
