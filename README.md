# 残光航路 ｜ AFTERGLOW VECTOR

群島の避難航路を切り開く、Windows x64 向けの1人用レールフライトシューティング。
CueEngine の CueRuntime から C++ の飛行、戦闘、画面遷移を動かします。現在は無音です。

![大渓谷で敵3機をロックオンした公開版の実機画面](Docs/Canyon.png)

まず「大渓谷練習」でツバメを選び、岩壁の狭い区間では中央を維持してください。
出口で正面に現れる3機の照準点を四隅のマークに収め、菱形が3つ並んだらミサイルを発射します。
緊急任務は出口から6秒以内に3機撃墜です。失敗しても航路は続きます。

## 起動

起動時に一度だけ、ツバメと航跡による4.5秒の演出が入ります。大きなロゴの下に「PRESS START BUTTON」が表示されたら、Enter またはゲームパッドの Start・A でメインメニューに進みます。演出中に押すとスキップでき、離してもう一度押すまでタイトルで待機します。

メインメニューは上下で選択、Enter・A で決定、Esc・B でタイトルに戻ります。機体選択や設定などから戻ると直前の項目を選択した状態で再開します。

Windows、Visual Studio 2026 の C++ 開発環境、CMake 4.2 以上、PowerShell 7.2 以上、Python 3.10 以上を使用します。
公開版で空を初めて生成する際は [FFmpeg](https://ffmpeg.org/download.html) を PATH に追加してください。制作素材リポジトリに原本がない場合は Poly Haven の CC0 素材を curl.exe で取得します。[素材と変換手順](Docs/Assets.md)を参照してください。
CueEngine Hub に `0.1.0-preview.63` をインストールし、ゲームのルートで次を実行してください。初回は仮モデルやシーンを自動生成します。ゲーム単体でビルドでき、非公開素材へのアクセスは不要です。

ロゴ原画のある環境では、文字の光沢、シアンの発光、矢印の噴射と残光を表示します。原画のない環境では線画で表示します。START で暗転し、空母格納庫で駐機中のツバメと左側のメニューを表示します。操作受付は1.8秒後です。両構成とも格納庫は3Dモデルです。制作素材版は素材側も #23 に更新すると牽引車が加わります。

「作戦開始」「大渓谷練習」を決定すると、格納庫のカメラが1.1秒で機体の側面に回り込みます。移動中は Esc・B で引き返せます。到着後は左右で機体を切り替え、Enter・A で出撃確認へ進みます。確認画面から戻ると機体を選び直せます。機体選択からメニューに戻ると、選んだ機体がそのまま駐機しています。

```powershell
pwsh -NoProfile -File Tools/Build.ps1
& ./Build/Windows/x64/Release/App/AfterglowVector.exe
```

Hub で直接開く場合は先に `python -B Tools/GenerateAssets.py` を実行してから `AfterglowVector.cueproj` を登録します。制作素材を利用できる場合は、[素材リポジトリの配置と同期方法](Docs/Assets.md)に従って `-LocalArt` でビルドします。

Hub の既定のインストール先以外を使う場合は `-EngineRoot` に SDK ディレクトリを渡してください。
起動には App フォルダー内のデータと DLL が必要です。Hub、SDK、生成済みの実行ファイルはリポジトリに含めていません。

| 操作 | キーボード | Xbox 配列 |
|---|---|---|
| 選択／決定／戻る | 方向キー／Enter／Esc | 十字キー／A／B |
| 移動と照準 | WASD | 左スティック |
| 機関砲／一斉発射 | J 長押し／K | X 長押し／A |
| 加速／減速 | Shift／Ctrl | RT／LT |
| 左右ロール | Q／E | LB／RB |
| 閃航／中断 | Space／Esc | Y／Menu |

機体決定後は格納庫から昇降機で上甲板へ進み、機体性能と全航路、先導任務を確認して発艦します。機体選択中にCueEngineのSceneStreamingで開始空域を先読みし、空母からそのまま操縦に移ります。通常は25秒、練習は5秒、再挑戦は2秒です。決定ボタンをいったん離し、Enter または A を0.5秒長押しすると最後の2秒の射出へ進みます。区間の移動中は5秒間、航路図に次の空域が表示されます。ウィンドウを閉じるか Alt+F4 で終了します。
解像度変更時の確認には Windows 製品版の Enter／Esc を使用します。

## 作戦

- 3機は速度、旋回時の横移動、耐久が異なります。3機目を失うと作戦終了です。
- 海上戦線 → 大渓谷 → 市街救援（都市上空・夜間工業地帯）または雲上突破（雲海・地下トンネル）→ 最終決戦。いずれも全長64 kmです。
- 分岐は4秒以内の手動確定を優先します。時間切れでは大渓谷の編隊殲滅とB以上で市街救援、その他は雲上突破に進みます。
- 撃破と高速飛行でゲージを蓄え、満タン時の閃航で最大5秒、世界速度を30%に落とします。上限は通常6枠、閃航中12枠です。
- 残光誘導は02〜06の任務達成後に出現します。終点前の光環を左、右、中央の順で通ると2,000点を一度だけ獲得します。
- 最終兵器は左右の排熱部を破壊してから中枢を狙ってください。緊急任務4件以上と総合A以上で「全船帰還」、それ以外のクリアは「航路再開」です。
- クリア時のみ経路別上位10件を保存します。大渓谷練習は記録対象外で、ポーズや結果から再挑戦できます。

![最終決戦で環塔の放熱器を捕捉する公開版の実機画面](Docs/Tower.png)

## 開発用の検証

```powershell
pwsh -NoProfile -File Tools/Test.ps1
pwsh -NoProfile -File Tools/TestStorage.ps1
pwsh -NoProfile -File Tools/Capture.ps1 -Stage 2 -Frames 400
pwsh -NoProfile -File Tools/Capture.ps1 -TitleTick 210 -Frames 48
pwsh -NoProfile -File Tools/Capture.ps1 -MenuTick 120 -Frames 48
pwsh -NoProfile -File Tools/Capture.ps1 -Screen 2 -Frames 48
```

基本テストは SDK を必要とせず、実際のゲームと同じヘッダーで飛行、戦闘、画面、セーブ、通しプレイを確認します。
既定の場所に SDK がある場合は、入力データの変換も検証します。
保存試験は Build.ps1 実行後、専用の検証領域を使って3プロセスで書込・読込・破損復旧を確認します。
定点撮影はビルド済みの製品版が必要です。`-Stage 0` は通常起動、1〜7 は各面の固定開始点です。
`-TitleTick` は起動からの時刻を1/60秒単位で固定します。0 は起動、270 からはタイトルでの入力待ちです。`-MenuTick` はタイトルで1.5秒待ってから開始ボタンを押した時点を 0 とし、30～48 が暗転、78 で項目が現れ始め、108 でメニューが揃います。`-MenuCursor 0` から `4` で上から順に選択行を指定し、`-MenuPad` を付けるとゲームパッド用の案内を表示します。`-Screen` では [画面番号の一覧](Docs/Validation.md) から固定画面を選べます。`-ScreenPad` を付けるとパッド向けの表示になります。`-Stage`、`-TitleTick`、`-MenuTick`、`-Screen` はいずれか一つを指定してください。
`Intermediate` に最終描画の PPM とレポートを出力します。グラフィックスパスの GPU 時間には CPU の処理や表示待ちを含みません。

[素材の出所とローカル版](Docs/Assets.md) ・ [実装と検証範囲](Docs/Validation.md) ・ [マイルストーン](https://github.com/tochouseito/AfterglowVector/milestones)

## ブランチ運用

既定の `release` に検証済みの版を置き、開発作業は `develop` から Issue ごとに分けます。
たとえば Issue #12 なら、作業ツリーが空であることを確認してから次のように開始します。

```powershell
git fetch origin
git switch -c issue/12-branch-workflow origin/develop --no-track
git push -u origin HEAD
```

実装ごとのコミットに Issue 番号を記載し、検証結果を残します。統合の順序は作業ブランチ → `develop` → `release` です。マージはリポジトリの管理者が行います。
[作業手順](AGENTS.md) ・ [Issue 一覧](https://github.com/tochouseito/AfterglowVector/issues)
