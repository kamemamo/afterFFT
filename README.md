# afterFFT

音声レイヤーの周波数帯（Bass / Mid / High / Custom）ごとの強さを 0〜100 のキーフレームにして、
エクスプレッションで他のプロパティを動かすための After Effects エフェクトプラグイン。

GitHub: https://github.com/kamemamo/afterFFT

使い方は図入りの [マニュアル](docs/マニュアル.md) を、設計の詳細は [docs/設計.md](docs/設計.md) を見てください。

## サンプル

`samples/` に、すぐに試せるサンプルプロジェクトがある。

1. `samples/afterFFT-sample.aep` を開く（`sample-beat.wav` と同じフォルダに置いたまま開く）。
2. **Bands** レイヤーのエフェクトコントロールで **Analyze** を押す。
3. 再生すると、4 つの円・値の表示・16 本のバー・背景のフラッシュが音に合わせて動く。

| ファイル | 内容 |
|---|---|
| `afterFFT-sample.aep` | サンプルプロジェクト（After Effects 2027 で保存。それより古い AE では開けない） |
| `sample-beat.wav` | サンプル用の 24 秒のビート。外部の音源は使わず `make_beat.py` で合成したもの |
| `make_sample.jsx` | 開いているプロジェクトに同じサンプルを作るスクリプト。古い AE ではこちらを使う（**ファイル → スクリプト → スクリプトファイルを実行**） |
| `make_beat.py` | `sample-beat.wav` を作り直すスクリプト（`python3 make_beat.py sample-beat.wav`） |

ビートは小節ごとに楽器が増える構成（キックとハイハット → ベース → スネアとリード → ブレイク）なので、
帯域ごとに動き出すタイミングが変わるのを確かめられる。

## ビルド

必要なもの: Xcode、CMake、After Effects SDK（`sdk/Examples/...` に置く。SDK はリポジトリに含まれないので、Adobe から入手する）

```bash
git clone https://github.com/kamemamo/afterFFT.git
cd afterFFT
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build
```

`build/AfterFFT.plugin` ができる。解析部分のテストは `./build/afterfft_core_tests`。

`./build/afterfft_cli 曲.wav` で、AE プラグインと同じ処理の結果をフレームごとの CSV で出せる
（既定はプラグインと同じ。`--floor -40`、`--absolute`（絶対 Floor）、`--band 60:120` などで設定を変えられる。AE を開かずに設定を試すとき用）。

## インストール（開発中）

AE はプラグインフォルダ内のシンボリックリンクをたどらないので、実物をコピーする。
最初に一度だけ、自分で書き込めるフォルダを作る（管理者パスワードが必要）。

```bash
sudo mkdir -p "/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore/afterFFT" && sudo chown "$USER" "/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore/afterFFT"
```

あとは `AFFT_INSTALL_DIR` を指定しておけば、ビルドのたびにそこへコピーされる。AE を再起動すると新しい版が読み込まれる。

```bash
cmake -S . -B build -DAFFT_INSTALL_DIR="/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore/afterFFT"
cmake --build build
```

`-DAFFT_DEBUG_LOG=ON` でビルドすると、`/tmp/afterfft.log` に動作ログ（呼ばれたコマンド、取り出した音声の長さと最大振幅など）が出る。

## 使い方

1. ヌルレイヤーなどに エフェクト → afterFFT → **afterFFT Audio Bands** を適用する。
2. **Audio Layer** で解析したい音声レイヤーを選ぶ。
3. 必要なら **Frequency Bands (Hz)** で帯域の範囲を変える。
4. **Keyframes** の **Analyze** ボタンを押す。エフェクトを載せたレイヤーの長さぶん、出力スライダー
   **Bass / Mid / High / Custom** に 1 フレームごとのキーフレームが入る（取り消し 1 回で戻せる）。
5. 動かしたいプロパティにエクスプレッションを書く。

```js
// スケールを低音で大きくする
s = thisComp.layer("Null 1").effect("afterFFT Audio Bands")("Bass");
[100 + s, 100 + s]
```

設定を変えたら、もう一度 Analyze を押すと前のキーフレームを書き直す（5 分半の曲で 3 秒ほど）。
**Show Meter** をオンにすると、レイヤー上に出力値のバーが表示される（下段: 赤 Bass、黄 Mid、水色 High、白 Custom。
上段: スペクトラム）。
ヌルレイヤーは画面に描かれないので、バーを見たいときは平面や調整レイヤーに適用する。

**Floor (dB)** は 0 として扱う下限。既定では **Floor From Peak** がオンで、帯域ごとの最大レベルから 30 dB 下までを 0〜100 に割り当てる
（曲の音量に左右されにくい）。もっとメリハリがほしければ -20 などに狭め、細かい音まで拾いたければ -40 などに広げる。
Floor From Peak をオフにすると、Floor は dBFS の絶対値になる（0.1.0 までの動き。当時の既定は -60）。

**FFT Size** は既定で 4096。2048 にすると時間の追従は速くなるが、帯域の境目付近の音が隣の帯域にも少し出る。
既定の Floor（相対 -30）なら漏れは下限より下で 0 になるが、Floor を -60 のように広げると目に見える
（例: 200Hz の正弦波で Mid が 40 前後になる）。

## スペクトラム（細かく分けた帯域）

**Spectrum** の **Band Count**（Off / 8 / 16 / 32、既定 16）で、**Spectrum Low〜High**（既定 40〜16000Hz）を
対数で等間隔に分けた帯域を、Analyze のときに **Spectrum Bands** の **Band 1〜N** にも書き出す（Band 1 が低音側）。
使わない Band は隠れる。本数が多いほど Analyze は少し長くなる（16 本で 3 秒ほど）。使わないなら Off にする。

バーを並べるときは、バーのレイヤー名を「Bar 1」にして、スケールに次のエクスプレッションを書く。
あとはレイヤーを複製すると名前が「Bar 2」「Bar 3」…と増え、それぞれが自分の番号の Band で動く。

```js
n = parseInt(thisLayer.name.replace(/\D/g, ""));   // レイヤー名の数字
v = thisComp.layer("Null 1").effect("afterFFT Audio Bands")("Band " + n);
[100, v]
```

（バーの原点を下端にしておくと、上に向かって伸びる。`testdata/setup_spectrum.jsx` が見本。）

- どの Band も、その帯域の中での最大を 100 にそろえるので、低音ほど大きいといった全体の傾きは出ない。
- 32 本にすると低音側の隣どうしがほぼ同じ動きになる（FFT の分解能の限界）。低音側も細かく見たいときは FFT Size を 8192 にする。

CLI では `--spectrum 16` で同じ帯域を CSV の後ろの列に出せる。

## 動作確認用の音声

`testdata/帯域テスト.wav`（8 秒）: 2 秒ずつ 200Hz → 1kHz → 8kHz → 90Hz の正弦波。

| 時間 | 音 | 反応するはずの出力 |
|---|---|---|
| 0〜2 秒 | 200Hz | Bass |
| 2〜4 秒 | 1kHz | Mid |
| 4〜6 秒 | 8kHz | High |
| 6〜8 秒 | 90Hz | Bass と Custom |
