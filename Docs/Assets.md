# 残光航路の素材台帳

## 公開対象

| 対象 | 作り方 | 収録先 |
|---|---|---|
| 自機・敵・最終兵器の仮モデル | 頂点、面、配色を数式で定義。機首を −Z、上を +Y に統一 | Assets/Content/Models |
| 渓谷の床、岩壁2種、岩柱、張り出し | 面の高さと岩層を数式で生成 | Assets/Content/Models |
| 海、建物、トンネル、遠景、エフェクト | 汎用メッシュを各ステージの配置規則で組み立て | Course.h、StageView.h |
| 空と材質 | 6面の空のグラデーションと発光色などを生成 | Assets/Content/Textures、Materials |
| 日本語ロゴ、照準、捕捉枠、警告 | 線分と CueEngine の文字・バーを組み合わせて描画 | Interface.h、StageView.h |

上記はこのゲーム用に実装したコードと、その生成データです。公開版は外部素材サイトからの画像、Tripo原本、変換後の専用モデル、音楽、効果音を含みません。
公開用のデータは `python -B Tools/GenerateAssets.py` で再生成できます。手作業でモデルを変更した場合は再生成前に差分を確認してください。
アプリの文字描画やランタイムには SDK の依存ライブラリを使用します。アプリを配布する場合は SDK の利用条件と同梱される各ライセンスを確認してください。

## 手元の制作素材

既存の Tripo 機体と Blender 渓谷モデルは元の Art ディレクトリに残します。
追加の自機、敵、ボスは Tripo Studio で生成し、作業用データは Git の対象外である Intermediate 配下に置きます。原本・変換済みモデルを含むローカル版の公開や配布は、権利と利用条件を確認するまで行いません。

| 名前 | 内容 |
|---|---|
| Player、Fighter | 既存のツバメと一般戦闘機 |
| Floor、WallA、WallB、Pillar、Overhang | 既存の渓谷部品 |
| PlayerB、PlayerC | ミサゴ、イヌワシ |
| Bomber、Ace、Heli、Drone、Ship、Boss | 爆撃機、高機動機、ヘリ、無人機、艦艇、環塔 |

ツバメは Art 配下の `PlayerFighter/PlayerFighter_Repaired.glb` を優先して読み込みます。修復版がない場合は従来の `PlayerFighter_Prototype.glb` を使います。初期版では機体に隙間があるため、制作素材版には修復版を推奨します。
修復版の取込時は、UVの継ぎ目で別々の頂点になっていても同じ座標を共有するものとして、各辺に逆方向の辺が1本ずつあるか検査します。検査に失敗した場合は変換を中止します。
GLBを差し替えたら `-LocalArt -ArtRoot ../ProjectAfterburn/Art` で素材を再生成してください。

`Tools/PrepareModels.py` は追加機体の GLB から三角形を減らします。Blender 5.3 に同梱された meshoptimizer の DLL をローカルで参照します。DLL はリポジトリに含めていません。標準の入力先は `Intermediate/Tripo/Raw/<名前>.glb` です。`--downloads` を指定するとホームディレクトリの `Downloads/Afterglow_<名前>.glb` を直接読み込みます。どちらの場合も出力先は `Intermediate/Tripo/Prepared` です。
追加8種類はモデルごとに向きを調整し、合計39,797,480三角形から205,862三角形に軽量化しました。
変換元によって軸、マテリアル、頂点の形式が異なるため、このプロジェクトの生成データ専用です。

```powershell
# 8種類をまとめて処理。個別に変換する場合は末尾に PlayerB などの名前を指定
python -B Tools/PrepareModels.py --downloads
pwsh -NoProfile -File Tools/Build.ps1 -LocalArt -ArtRoot ../ProjectAfterburn/Art
```

`-ArtRoot` を渡すとモデルとテクスチャをゲーム用に変換し、Prepared にない機種は公開版と同じ仮モデルで補います。再ビルド時は変換済みデータがあれば `-LocalArt` のみで起動パッケージを作れます。
ローカル版の出力先は `Intermediate/LocalArt/Build/Windows/x64/Release/App` です。
