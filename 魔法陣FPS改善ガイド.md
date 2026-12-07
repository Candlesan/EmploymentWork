# 連射魔法の魔法陣 FPS改善ガイドマップ（2026/12/7）

## 0. わかっていること（計測結果）

| 条件 | FPS |
|---|---|
| 魔法陣なし（PlayEffect をコメントアウト） | 144 |
| 魔法陣あり（元の設定） | 1人で連射中 100前後、2人なら100以下 |
| 魔法陣あり・ノード1つ・最大同時生存数10 | 110前後 |
| ライトを外した魔法陣 | 変化なし |
| STEP 1（プール化）後・本来の魔法陣 | 100前後 |
| STEP 1 後・ライトとぼんやりした光を外した版（パーティクル1ノード） | 120前後 |
| STEP 1 後・バイトニックソートをコメントアウト（計測用） | 140前後 |

**最終結論（12/7）：残りの重さの正体は、パーティクルのシステム1個ごとに毎フレーム走るバイトニックソート。**
対応：魔法陣はメッシュに置き換える（STEP 3-a）。ソートの軽量化は STEP 5 に残しておく。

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

### 3-c. ~~ソートを止める~~ → できない（STEP 5 を参照）
- ソートは「奥から順に並べる」だけじゃなく、「生きている粒を配列の前に詰める」役目もある
- emit・update・描画が全部それを前提にしているので、加算ブレンドでも飛ばすと粒が消えたり、死んだ粒が残ったりする

---

## STEP 4：ライトまわりの整理【ついで】

- **ライトの順番のバグ**：`ModelRenderer.cpp:95-96` で、エフェクトのライトを先に、ステージのライトをあとに詰めている → エフェクトのライトが32個に届くとステージのライトが消える。**ステージのライトを先に詰める**ように入れ替える
- **近いライトの合体**：`CustomEffectManager::CollectLights` で、近い位置（1m以内など）のライトを1個にまとめる（位置は平均、色×強さは足し算、範囲は大きいほう）
- クラスターフォワードは、ライトが**バラけてる**ときに効く。魔法陣のライトはプレイヤーの近くに固まっているので、今回は不要

---

## STEP 5：バイトニックソートを軽くする【あとで・全パーティクルに効く】

### なぜ重いか
`compute_particle_system::update`（`compute_particle_system.cpp:338-364`）で、システム1個ごとに毎フレーム：
- 粒128個なら 7段階（log2(128)）
- 1段階ごとに `UpdateSubresource`（定数バッファの書き換え）＋ `Dispatch`
- 魔法陣2ノード × 同時に数個 × 2人 → **毎フレーム数百回の小さい命令**

ソート1回の計算は軽い。重いのは**命令の回数**と、**同じ定数バッファを1フレームに何百回も書き換えること**（ドライバーが裏でバッファのコピーを作り続ける）。

### ソートの比べ方（変えないこと）
`compute_particle_bitonic_sort.hlsli:6`
```hlsl
return (x0.alive > x1.alive || (x0.alive == x1.alive && x0.depth > x1.depth));
```
1. 生きている粒を前に詰める（emit・update・描画が前提にしている）
2. 奥から手前に並べる（半透明をきれいに描くため）

---

### 5-a. 段階ごとの定数バッファを最初に作っておく【簡単・おすすめ】
毎回 `UpdateSubresource` で書き換える代わりに、**段階ごとの値が入った定数バッファを最初に全部作っておいて、差し替えるだけ**にする。
値（increment と direction）は粒の数だけで決まるから、コンストラクタで計算できる。

**compute_particle_system.h**
```cpp
// ソートの1ステップ分
struct SortStep
{
    Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer; // このステップ用の値が入った定数バッファ
    bool useC2;   // true: c2 シェーダー（まとめて処理）、false: b2 シェーダー
    UINT groups;  // Dispatch する数
};
std::vector<SortStep> sortSteps;
```

**コンストラクタ（num_particles が決まったあと）**
```cpp
// 今の update と同じ順番で、ステップを全部並べておく
float f_exponent = log2f(static_cast<float>(num_particles));
UINT  exponent = static_cast<UINT>(ceilf(f_exponent) + 0.5f);
for (UINT i = 0; i < exponent; ++i)
{
    UINT increment = 1 << i;
    for (UINT j = 0; j < i + 1; ++j)
    {
        bitonic_sort_constants constant{};
        constant.increment = increment;
        constant.direction = 2 << i;

        SortStep step;
        step.useC2 = (increment <= BitonicSortC2Thread);
        step.groups = step.useC2
            ? num_particles / 2 / BitonicSortC2Thread
            : num_particles / 2 / BitonicSortB2Thread;

        // 中身を最初に入れて作る（あとから書き換えないので IMMUTABLE）
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(bitonic_sort_constants); // 16の倍数になっているか確認
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA data{ &constant };
        device->CreateBuffer(&desc, &data, step.constantBuffer.GetAddressOf());

        sortSteps.push_back(step);

        if (step.useC2) break;   // 今のコードと同じ：c2 を使ったらこの段階は終わり
        increment /= 2;
    }
}
```

**update のソート部分**
```cpp
ID3D11ComputeShader* current = nullptr;
for (const SortStep& step : sortSteps)
{
    ID3D11ComputeShader* shader = step.useC2 ? sort_c2_shader.Get() : sort_b2_shader.Get();
    if (shader != current) // 同じシェーダーなら設定し直さない
    {
        immediate_context->CSSetShader(shader, nullptr, 0);
        current = shader;
    }
    immediate_context->CSSetConstantBuffers(11, 1, step.constantBuffer.GetAddressOf()); // 差し替えるだけ
    immediate_context->Dispatch(step.groups, 1, 1);
}
```

**確認**
- 粒の数が同じなら、ステップの中身は全部のシステムで同じ → 余裕があれば `static` にして全システムで共有してもいい
- `bitonic_sort_constants` のサイズが16の倍数か確認（定数バッファのルール）
- 見た目が前と変わらないこと（半透明の重なり順・粒が欠けない）を確認する

---

### 5-b. 粒が全部死んでいるシステムは update ごと飛ばす【効果大】
今は、粒が1個も生きていなくても、毎フレーム begin_frame・update・ソート・end_frame が全部走っている。
CPU側で「最後の粒が死ぬ時刻」を覚えておいて、過ぎていたら全部スキップする。

**compute_particle_system.h**
```cpp
float systemTime = 0.0f;   // このシステムの経過時間
float aliveUntil = 0.0f;   // この時刻までは粒が生きている可能性がある
```

**emit（粒を出すとき）**
```cpp
// parameter.y が寿命
aliveUntil = (std::max)(aliveUntil, systemTime + data.parameter.y);
```

**update の最初**
```cpp
systemTime += elapsed_time;

// 出す予定の粒がなくて、全部の粒の寿命が過ぎていたら何もしない
if (emit_particles.empty() && systemTime > aliveUntil && one_shot_initialize)
{
    return;
}
```

**気をつけるところ**
- 描画側も飛ばす（生きている数は0のままなので描いても何も出ないが、命令の数を減らすため）
- `clear()` を呼んだときは `aliveUntil = systemTime;` に戻す
- トレイルを使うノードは、粒が死んだあとも帯が少し残るなら、その分だけ `aliveUntil` に足す
- 寿命がランダム（振れ幅あり）なら、`parameter.y` には実際に決まった寿命が入っているか確認する

---

### 5-c. もっと根本的にやるなら【1/20以降・発展】
- **全システムをまとめて1回でソートする**：システムごとにソートせず、全部の粒を1つの大きいバッファに入れて1回だけソートする。命令の数が「システムの数」に比例しなくなる。ただし作り直しが大きい
- **加算用に「詰めるだけ」の処理を作る**：加算ブレンドでは奥から順の並びはいらないので、生きている粒を前に詰める処理（Append/Consume バッファやプレフィックスサム）だけにする。シェーダーの書き換えが必要

### 面接で話すなら
「魔法陣を追加して 144 → 100 に落ちた → コメントアウトとノード削減で切り分け → プール化で生成コストを消した → それでも残った重さはソートの命令回数だと計測で特定 → 魔法陣はメッシュ化、ソートは定数バッファの事前作成と停止中システムのスキップで命令数を減らした」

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
