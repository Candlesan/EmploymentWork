# 連射魔法の魔法陣 FPS改善ガイドマップ（2026/12/7）

## 0. わかっていること（計測結果）

| 条件 | FPS |
|---|---|
| 魔法陣なし（PlayEffect をコメントアウト） | 144 |
| 魔法陣あり（元の設定） | 1人で連射中 100前後、2人なら100以下 |
| 魔法陣あり・ノード1つ・最大同時生存数10 | 110前後 |
| ライトを外した魔法陣 | 変化なし |

**結論：粒の数やライトは主な原因じゃない。「魔法陣を1個作って動かす」こと自体の固定コストが重い。**

### 原因（コードで確認済み）
1. **撃つたびに作り直している**
   - `RapidMagic::Update` → `CustomEffectManager::PlayEffect`（`CustomEffectManager.cpp:30`）
   - 毎回 `make_unique<CustomEffect>()` → `Initialize` → パーティクルノードごとに `Compute_Particle` を新しく作る
   - `compute_particle_system` のコンストラクタ（`compute_particle_system.cpp:183-198`）で **.cso を12個ディスクから読み込んで、シェーダーを作っている**
   - 同じ場所でバッファ・SRV・UAVも毎回作っている
   - `GpuResourceUtils::Load〇〇Shader` はキャッシュなしで毎回 `fopen` → `Create〇〇Shader`（OneDrive の下なので読み込みはなおさら遅い）
2. **生きている魔法陣1個ごとに、毎フレームの固定コストがかかる**
   - 粒の数は最低128に切り上げ（`compute_particle_system.cpp:31`）→ 10個にしても init/emit/update/ソートの Dispatch はほぼ同じ
   - 魔法陣の数は「連射の速さ × 寿命」で増える → 2人だと倍

---

## STEP 1：魔法陣を使い回す（プール化）【効果大・優先】

### 方針
`PlayEffect` の中で「新しく作る」代わりに「終わったものを使い回す」ようにする。
**マネージャーの中だけで完結するので、`RapidMagic` もほかの魔法も書き換え不要。ハンドルもそのまま使える。**

### 使える部品（もうある）
- `CustomEffect::Play()`（`CustomEffect.cpp:174`）は、ノードの時間やフラグを全部リセットする → **作り直さなくても再生し直せる**
- `CustomEffect::Stop()` は粒を `Clear` してくれる

### 変更点
**CustomEffectManager.h**
```cpp
// 終わったエフェクトを名前ごとにためておく
std::unordered_map<std::string, std::vector<std::unique_ptr<CustomEffect>>> pool;
// 再生中のエフェクトがどの名前か覚えておく（プールに戻すとき用）
std::unordered_map<EffectHandle, std::string> activeNames;
```

**PlayEffect**
```cpp
std::unique_ptr<CustomEffect> effect;
auto& list = pool[effectName];
if (!list.empty())
{
    effect = std::move(list.back()); // 使い回す
    list.pop_back();
}
else
{
    effect = CreateEffect(effectName); // ないときだけ作る
    if (!effect) return InvalidEffect;
}
effect->Play(position, angle, scale);

EffectHandle handle = nextHandle++;
activeNames[handle] = effectName;
activeEffects[handle] = std::move(effect);
return handle;
```

**Update（終わったものを消す代わりにプールへ戻す）**
```cpp
if (it->second->IsFinished())
{
    it->second->Stop(); // 粒を確実に消しておく
    pool[activeNames[it->first]].push_back(std::move(it->second));
    activeNames.erase(it->first);
    it = activeEffects.erase(it);
}
```

**StopAll / Clear** では `pool` と `activeNames` も一緒に消す。

### 気をつけるところ
- `ApplyConfig`（エディターのプレビュー）で設定が変わったとき、プールにある古いものは設定が古いまま → エディターで JSON を保存し直したら、その名前の `pool` を消す
- 魔法陣の寿命より連射が速いと、最初の数発は作られる（6〜10個くらい）。気になるなら `Initialize` で先に何個か作ってプールに入れておく（プリウォーム）
- `IsFinished` になる前に、粒が残ったまま戻らないか確認する（`Stop()` を呼ぶので大丈夫なはず）

### 期待できる効果
- 撃つたびの .cso 読み込み・バッファ作成がなくなる（最初の数発だけ）
- 毎フレームの固定コストは残るので、STEP 3 も合わせて検討する

---

## STEP 2：シェーダー読み込みをキャッシュする【効果中・全体に効く】

### 方針
`GpuResourceUtils::Load〇〇Shader` に、**ファイル名 → 作ったシェーダー** の static なキャッシュを持たせる。
2回目からはファイルを読まずに、キャッシュから返すだけにする。

### 例（コンピュートシェーダー）
```cpp
HRESULT GpuResourceUtils::LoadComputShader(ID3D11Device* device, const char* filename, ID3D11ComputeShader** compute_shader)
{
    static std::unordered_map<std::string, Microsoft::WRL::ComPtr<ID3D11ComputeShader>> cache;

    auto it = cache.find(filename);
    if (it != cache.end())
    {
        *compute_shader = it->second.Get();
        (*compute_shader)->AddRef(); // 呼び出し側の ComPtr が Release するので参照を増やす
        return S_OK;
    }

    // ……今までどおり読み込み・作成……

    if (SUCCEEDED(hr)) cache[filename] = *compute_shader;
    return hr;
}
```
- Pixel / Geometry も同じ形
- **Vertex はインプットレイアウトも一緒に作っているので要注意**：キャッシュのキーは「ファイル名」だけにして、レイアウトはシェーダーと一緒にキャッシュする（同じ .cso を違うレイアウトで使っている場所がないか先に確認）
- `AddRef` を忘れると、二重 Release で落ちる

### 期待できる効果
- 魔法陣だけでなく、ヒット・トレイル・ほかのパーティクルエフェクトの作成も全部軽くなる
- STEP 1 をやれば魔法陣での効果は小さくなるが、保険として入れておく価値はある

---

## STEP 3：毎フレームの固定コストを下げる【必要なら】

STEP 1 と 2 のあとで、まだ連射中に 144 から大きく落ちるならここ。

### 3-a. 魔法陣の絵をパーティクルにしない
- 魔法陣の絵（`mc_white.png`）は1枚の板で十分
- Ring ノードや Mesh ノード（板メッシュ）に置き換えると、コンピュートの Dispatch がゼロになる
- ぼんやりした光（Node 2 の `Particle_Soft.png`）も、本当に粒が必要か見直す

### 3-b. 魔法陣の数を減らす
- スロットごとに魔法陣は1個だけにする（同じスロットで連続して撃つときは、新しく出さずに今あるものを `Play` し直す）
- 同時に出る数が「スロットの数」で固定される

### 3-c. ソートを止める
- 加算ブレンドなら、奥から手前に並べる必要はない → 加算のときはバイトニックソートを飛ばすオプションをつける

---

## STEP 4：ライトまわりの整理【ついで】

- **ライトの順番のバグ**：`ModelRenderer.cpp:95-96` で、エフェクトのライトを先に、ステージのライトをあとに詰めている → エフェクトのライトが32個に届くとステージのライトが消える。**ステージのライトを先に詰める**ように入れ替える
- **近いライトの合体**：`CustomEffectManager::CollectLights` で、近い位置（1m以内など）のライトを1個にまとめる（位置は平均、色×強さは足し算、範囲は大きいほう）
- クラスターフォワードは、ライトが**バラけてる**ときに効く。魔法陣のライトはプレイヤーの近くに固まっているので、今回は不要

---

## 進め方と確認

| 順番 | やること | 確認方法 |
|---|---|---|
| 1 | STEP 1 プール化 | 1人で連射して FPS を見る（目標：130以上） |
| 2 | STEP 2 シェーダーキャッシュ | 起動・エフェクト再生で落ちないか、エディターのプレビューが動くか |
| 3 | 2人で連射 | まだ大きく落ちるなら STEP 3 |
| 4 | STEP 4 | ライトの多いエフェクトでステージのライトが消えないか |

### 注意
- ソースファイルは Shift-JIS のものがあるので、エディターで保存するときに文字コードを変えないこと
- ヘッダーにメンバーを足したら、変な挙動が出たらまずリビルド（OneDrive の下なのでビルドが古いまま残りやすい）
- 毎回 Release ビルドでも FPS を見る（Debug だけで判断しない）
