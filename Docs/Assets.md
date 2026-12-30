# 残光航路の素材台帳

## 公開対象

| 対象 | 作り方 | 収録先 |
|---|---|---|
| 自機・敵・最終兵器の仮モデル | 頂点、面、配色を数式で定義。機首を −Z、上を +Y に統一 | Assets/Content/Models |
| 渓谷の床、岩壁2種、岩柱、張り出し | 面の高さと岩層を数式で生成 | Assets/Content/Models |
| 海、建物、トンネル、遠景、エフェクト | 汎用メッシュを各ステージの配置規則で組み立て | Course.h、StageView.h |
| 空と材質 | Poly Haven の青空を6面に変換。発光色などを生成 | Assets/Content/Textures、Materials |
| 素材未取得時の線画ロゴ、照準、捕捉枠、警告 | 線分と CueEngine の文字・バーを組み合わせて描画 | Interface.h、StageView.h |

公開リポジトリには生成ツールとゲームコードを収録しています。`Assets/Content` はビルド用の生成先です。公開ビルドには CC0 の空を使用します。Tripo原本、変換後の専用モデル、音楽、効果音は含みません。
公開用のデータは `python -B Tools/GenerateAssets.py` で再生成できます。手作業でモデルを変更した場合は再生成前に差分を確認してください。
アプリの文字描画やランタイムには SDK の依存ライブラリを使用します。アプリを配布する場合は SDK の利用条件と同梱される各ライセンスを確認してください。

## 青空の出典と再生成

[Poly Haven の Kloppenheim 05 (Pure Sky)](https://polyhaven.com/a/kloppenheim_05_puresky) を使用。撮影は Greg Zaal、空の編集は Jarod Guest。[CC0 1.0](https://polyhaven.com/license) で改変・再配布可能です。原本は `Art/Sky/kloppenheim_05_puresky_8k.hdr`、変換先は `Textures/Afterglow.dds` です。旧版と同じアセットIDを使用します。

- 制作素材版では変換済みDDSを同期します。原本の再変換には HDR、tonemap、zscale、curves、v360 に対応する [FFmpeg](https://ffmpeg.org/download.html) が必要です。
- 公開版の生成では、隣の素材リポジトリの原本、`Intermediate/Sky` のキャッシュ、Poly Haven 公式配布元の順で探します。ダウンロードには curl.exe を使用し、SHA-256 が一致した原本だけを変換します。
- 8192×4096 の全天球を sRGB に変換し、明るさと色を調整して DirectX の面順で格納します。1面2048×2048、RGBA8、6面で96 MiBです。タイトルは見上げて撮影し、飛行中は通常のカメラを使います。夜間の工業地帯は月と星の背景を維持します。

```powershell
python -B Tools/GenerateAssets.py --sky-only
python -B Tests/SkyChecks.py
```

`--sky-only` はモデルとシーンを保持し、空と対応するメタデータだけを書き出します。制作素材側を更新する場合は `--output ../AfterglowVectorAssets/Content` と `--output ../AfterglowVectorAssets/Public` にも同じ変換を適用します。

## タイトルロゴ

`AfterglowVectorAssets/Art/HUD/AfterglowVectorLogo.png` は本作用に画像生成した透過PNGです。和文・英文をまとめた2172×724の一枚絵を使用します。制作素材版・仮機体版とも、原画がある環境で生成すると `Textures/TitleLogo.png`、透過部分を除外する材質、表示用のモデルを登録します。仮機体版にもこの画像が入るため、ビルド済みデータは公開リポジトリに追加しません。

既存データのロゴだけを更新する場合は、ゲーム側で次を実行します。原画のファイル名、寸法とRGBA形式は維持してください。

```powershell
python -B Tools/GenerateAssets.py --logo-only --output ../AfterglowVectorAssets/Content
python -B Tools/GenerateAssets.py --logo-only --output ../AfterglowVectorAssets/Public
```

タイトルでは次の3層をカメラ正面に投影します。寸法は960×540の基準座標です。

| シーン内の名前 | 役割 | 生成方法 |
|---|---|---|
| `Logo_White_0` | 正面 | 原画を3対1で使用し、自己発光色で表示 |
| `Logo_Steel_0` | 濃紺の側面 | 同じアルファ輪郭を右4px・下5pxへずらした9断面を1モデルに格納 |
| `Logo_Dark_0` | 影 | 原画のアルファを倍密度で6px相当ぼかし、45%の半透明材質で合成。静止時の位置は右5px・下8px |

原画から影を再生成するには FFmpeg の `gblur` が必要です。起動時は2.19秒でロゴが現れ、2.54秒で手前にせり出し、2.86秒で着地します。一度跳ね返り、3.09秒で静止します。スキップ時は最終位置を使います。素材リポジトリのない新規ビルドでは線画を使います。

### タイトルの光と衝撃波

`Tools/TitleMaterials.py` が Preview 63 の Material Graph を生成します。正面のグラフは32命令です。原画の赤と青の差から橙の矢印とシアンの文字を分け、光沢位置、残光位置、発光色、フラッシュを個別に変えます。ロゴを差し替える際は `TitleLighting.h` の矢印の高さと先端位置も合わせます。

光芒は `TitleLight` を最大12枚、波面は `TitleWave` を最大2枚使います。いずれもカメラ正面の板で、透明度をグラフで計算します。START 後は黒いフェードで格納庫に切り替えます。従来の `TitleRefraction.cuefx` は既存データとの互換性のため登録のみ行います。

### 飛行時の噴射（#56）

`Tools/GenerateAssets.py` の `engine_lights` が `Scenes/Main.cuescene` に発光板12枚と陽炎2個を登録します。発光板は `TitleLight` のモデルとマテリアルを共有し、左右の排気口で各6枚まで使用します。陽炎は `Effects/JetHeat.cuefx` で再生します。制作素材版では素材側の同名ブランチからこの2ファイルを揃えてください。公開用の簡易モデル版は通常のビルド時に生成します。

## 空母の格納庫

04B「地下基地」（内部ID 6）は `Tools/CoastalBase.py` と `Assets/Source/Native/BaseRoute.h` の節点から両岸・基地の断面を組み立てます。入口 1,750 m から出口 11,750 m までは 1 km ごとの10区画です。両端の外景を含む12モデルに岩扉の左右2モデルを加えました。変更した `Inlet`、`Outlet`、`RockLeft`、`RockRight` と `Stage06_Tunnel.cuescene` は素材側 #38 で揃えます。シーン ID とファイル名は旧版から維持しています。既存の機体・材質を再利用しています。

#39 の経路を使う場合は、非公開素材も `issue/39-deep-base` 以降の同じ経路の版を使ってください。`BaseRoute.h` の `k_basePath` が経路、`k_baseBypass` が回避位置です。`Tools/CoastalBase.py` が両方を読み取り、飛行座標と同じ補間で壁、天井、床、支柱、配管を配置します。Generator と Reactor の境界は開放し、二つのモデルで一つの大空洞を構成しています。経路を変更したときは両方の素材セットを再生成してください。

ゲームでは `Main.cuescene`、`Title.cuescene`、`Carrier.cuescene`、7つの `Stage*.cuescene` を同じ版で揃えます。素材リポジトリの #34 以降が対象です。Blenderで確認するための海面は飛行甲板モデルに含めず、ゲーム内では空域側が海面を描きます。

発艦用の編集データは素材リポジトリの `Art/Hangar/Sortie.blend` です。格納庫、格納庫側の可動柵、17 m四方の昇降機、8 m上の飛行甲板、艦橋、牽引車を同一座標系に配置しています。Blenderの再出力には `Tools/ExportCarrierBay.py` と未使用の出力名を使います。元の `Bay02.blend` はそのまま残しています。

制作素材版の艦橋は Tripo Studio から取得した GLB を1,966,162三角形から23,634三角形に削減しています。原本を使う場合は `python -B Tools/PrepareModels.py --downloads Island` の出力を素材側の `Art/Prepared/Island.glb` に配置します。公開版では `Tools/CarrierBay.py` の簡易艦橋と牽引車を使用します。公開版には制作モデルとそのテクスチャを含めません。

格納庫の表示には `Hangar` を使います。出撃時は固定部分の `LaunchBay`、安全柵の `Gate`、牽引車の `Tug`、飛行甲板の `FlightDeck`、昇降機の `Lift` に切り替えます。車輪止めを外すときは `Gear` から `Rolling` に切り替えます。

両構成で `Tools/CarrierBay.py` の立体形状を使います。甲板は30 m × 24 m、天井高は7 mです。構造材、通路、照明、整備棚、開口部と海面を `Hangar_White.cuemodel` にまとめます。甲板の鋼板と照り返しは手続き的に作った静的な床材です。空には既存のスカイボックスを使います。

制作素材版は Tripo Studio の車両を全長3 mに調整して組み込みます。元の GLB はローカルで保管します。軽量版を再作成する場合は `python -B Tools/PrepareModels.py --downloads Tug` の出力を素材側の `Art/Prepared/Tug.glb` に置きます。

格納庫のみを更新するにはゲームのルートで次のコマンドを実行します。`--art` は制作素材版にのみ指定します。

```powershell
python -B Tools/GenerateAssets.py --hangar-only --art ../AfterglowVectorAssets/Art --output ../AfterglowVectorAssets/Content
python -B Tools/GenerateAssets.py --hangar-only --output ../AfterglowVectorAssets/Public
```

編集用の `Art/Hangar/Bay02.blend` は同じ手順で形状を組み立てた部位別のデータです。Blender 5.3 で再出力する場合は以下のように新しい名前を指定します。ゲーム側で読むのは生成した CUEMODL2 なので、Blender での手直しは自動反映されません。

```powershell
blender --background --factory-startup --python-exit-code 1 --python Tools/ExportCarrierBay.py -- ../AfterglowVectorAssets/Art/Hangar/Bay02-new.blend
```

## 手元の制作素材

制作素材は別の非公開リポジトリ `AfterglowVectorAssets` で管理します。ゲーム本体の隣に置き、素材側で `git lfs pull` を実行します。初回移行時の素材コミットは `aa9adf8` です。両方を変更する場合は、ゲーム側の Issue 番号を使い、それぞれの develop から同名の作業ブランチを作成します。

| 素材側の場所 | 内容 |
|---|---|
| Art | 制作元のGLB、Blenderファイル、HUD、VFX、検証用の画像と動画 |
| Art/Prepared | 軽量化した追加機体と艦艇・ボス |
| Content | 制作素材版のゲームデータ。ゲーム側の `Tools/Build.ps1 -LocalArt` が `Intermediate/LocalArt/Content` に同期 |
| Public | 生成ツールで再現する仮モデル版の照合用データ |

元の大容量ダウンロード8点はPCだけに残します。制作素材版の公開や再配布は権利と利用条件を確認するまで行いません。

| 名前 | 内容 |
|---|---|
| Player、Fighter | 既存のツバメと一般戦闘機 |
| Floor、WallA、WallB、Pillar、Overhang | 既存の渓谷部品 |
| PlayerB、PlayerC | ミサゴ、イヌワシ |
| Bomber、Ace、Heli、Drone、Ship、Boss | 爆撃機、高機動機、ヘリ、無人機、艦艇、環塔 |

ツバメは Art 配下の `PlayerFighter/PlayerFighter_Repaired.glb` を優先して読み込みます。修復版がない場合は従来の `PlayerFighter_Prototype.glb` を使います。初期版では機体に隙間があるため、制作素材版には修復版を推奨します。
修復版の取込時は、UVの継ぎ目で別々の頂点になっていても同じ座標を共有するものとして、各辺に逆方向の辺が1本ずつあるか検査します。検査に失敗した場合は変換を中止します。
GLBを差し替えたら `-LocalArt -ArtRoot ../AfterglowVectorAssets/Art` で素材を再生成してください。

`Tools/PrepareModels.py` は追加機体の GLB から三角形を減らします。Blender 5.3 に同梱された meshoptimizer の DLL をローカルで参照します。DLL はリポジトリに含めていません。標準の入力先は `Intermediate/Tripo/Raw/<名前>.glb` です。`--downloads` を指定するとホームディレクトリの `Downloads/Afterglow_<名前>.glb` を直接読み込みます。どちらの場合も出力先は `Intermediate/Tripo/Prepared` です。
追加8種類はモデルごとに向きを調整し、合計39,797,480三角形から205,862三角形に軽量化しました。
変換元によって軸、マテリアル、頂点の形式が異なるため、このプロジェクトの生成データ専用です。

```powershell
# 変換する機種名を指定。全原本がある場合は機種名を省略できる
python -B Tools/PrepareModels.py --downloads PlayerB
# 変更したGLBを素材側の Art/Prepared に反映してから変換
pwsh -NoProfile -File Tools/Build.ps1 -LocalArt -ArtRoot ../AfterglowVectorAssets/Art
```

`-ArtRoot` を渡すとモデルとテクスチャを変換します。`Art/Prepared` がなければ旧構成の `Intermediate/Tripo/Prepared` を参照し、含まれない機種には仮モデルを使います。変換結果を検証し、素材側の Content に反映してからコミットします。`-LocalArt` のみで再ビルドすると、素材側の Content を優先し、差し替え前のデータは Intermediate/ContentPrevious-* に残します。
ローカル版の出力先は `Intermediate/LocalArt/Build/Windows/x64/Release/App` です。

## 21面構成の地形とシーン

追加14面の地形は `Tools/Expedition.py` と `Assets/Source/Native/Expedition.h` で設計し、生成時に各面の静的な地形を1モデルにまとめます。既存の機体・艦船・兵器を共用し、天候表現、可動する機構、敵と誘導灯を実行時に重ねます。新しい音源はありません。

素材リポジトリでは `issue/40-campaign-21` 以降の `Content` と `Public` を使います。追加対象は両方に `Models/Landscape8_White.cuemodel` ～ `Landscape21_White.cuemodel` と `Scenes/Stage08_Fleet.cuescene` ～ `Stage21_Spire.cuescene` です。シーンとモデルの番号は内部IDです。最終決戦は画面上の13に対して内部IDは7です。
