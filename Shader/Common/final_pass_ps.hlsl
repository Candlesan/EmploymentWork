#include "fullscreen_quad.hlsli"
#include "shading_functions.hlsli"
#include "../bloom/bloom.hlsli"
#include "../Fog/Fog.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);
Texture2D texture_maps[4] : register(t0); // t0:シーン t1:ブルーム t2:歪み t3:霧

// カラーフィルター
cbuffer ColorFilter : register(b10)
{
    float hueShift;
    float saturation;
    float brightness;
    float split_strength; // スプリットトーンの強さ（0で効果なし）
    float4 shadow_color; // 暗部の色
    float4 highlight_color; // 明部の色
}

// ACES用の色空間に変換する
static const float3x3 ACESInputMat = {
    0.59719, 0.35458, 0.04823,
    0.07600, 0.90834, 0.01566,
    0.02840, 0.13383, 0.83777
};
// モニター用の色空間に戻す
static const float3x3 ACESOutputMat =
{
    1.60475, -0.53108, -0.07367,
    -0.10208, 1.10813, -0.00605,
    -0.00327, -0.07276, 1.07602
};
// 映画っぽいライトのカーブを掛ける
float3 RRTAndODTFit(float3 v)
{
    // 本来は重い処理だから近似値を取った値を使う
    // 暗いとき：分子がほぼ0、分母が0.238081f→暗いところが黒く沈む
    // 明るいとき:分子も分母もv*vになる->1.0に近づいて白くなる
    // その間がSカーブになって中間のコントラストが強くなる
    float3 a = v * (v + 0.0245786f) - 0.000090537f; // 分子
    float3 b = v * (0.983729f * v + 0.4329510f) + 0.238081f; // 分母
    return a / b;
}
float3 aces_fitted(float3 color)
{
    color *= exposure;
    color = mul(ACESInputMat, color); // 行列を掛ける
    color = RRTAndODTFit(color);
    color = mul(ACESOutputMat, color);
    return saturate(color);
}

// トーンマッピング
float3 reinhard_tone_mapping(float3 color)
{
    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    float tone_mapped_luma = (luma * exposure) / (1. + luma * exposure);
    color *= tone_mapped_luma / max(luma, 1e-5);
    return color;
}

// 映画業界でも使ってるACESトーンマッピング
float3 aces_tone_mapping(float3 color)
{
    color *= exposure; // 既存の露光を適用
    
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    
    // saturateは入力された値を「0.0f～1.0f」の範囲に収める関数
    return saturate((color * (a * color + b)) / (color * (c * color + d) + e));
}

float3 colorFilter(float3 color)
{
    // 色温度(マイナス：暖色　プラス：感触)
    // 赤と青の強さを逆転して画面全体を青っぽくする
    // 写真に使うホワイトバランスの考え
    // 夕日や電球はオレンジ寄りに
    // 月明りや曇り空は青寄りに
    color *= float3(1.0 - hueShift * 0.1f, 1.0f, 1.0f + hueShift * 0.1f);
    
    // コントラスト(0.5を中心に差を広げる)
    // 明暗の差を広げる処理
    // 暗いところをもっと暗く
    // 明るいところをもっと明るく
    color = (color - 0.18f) * brightness + 0.18f;
    
    // 彩度と混ぜる
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f)); // 同じ成分を掛けて足す(色の明るさを1つの数字にしたいときのテクニック)
    color = lerp(luma.xxx, color, saturation);
    
    // スプリットトーン（暗いところに shadow_color、明るいところにhighlight_colorをのせる）
    luma = saturate(luma);
    float3 tone = lerp(shadow_color.rgb, highlight_color.rgb, luma);
    color = lerp(color, color * tone * 2.0f, split_strength); // toneが灰色だったら変化なし
    
    return saturate(color);
}

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 offset = texture_maps[2].Sample(sampler_states[POINT], pin.texcoord).rg; // 元画像
    float2 uv = pin.texcoord + offset; // 位置を決める
    
    // 値があったら歪ませる
    float4 color = texture_maps[0].Sample(sampler_states[LINEAR], uv); // LINEARにして滑らかにする
    float4 bloom = texture_maps[1].Sample(sampler_states[LINEAR], uv); // シーンだけずらすと光のにじみがガタつくからずらす
    float depth = texture_maps[3].Sample(sampler_states[POINT], uv).r;
    
    float3 fragment_color = CulcFog(color.rgb, uv, depth);
    fragment_color += max(0, bloom.rgb);
    
    float alpha = color.a;

	// トーンマップ
    fragment_color = aces_fitted(fragment_color);
    
	// カラーフィルター
    fragment_color = colorFilter(fragment_color);
    
    // sRGB空間へ
    fragment_color = pow(fragment_color, 1.0f / GammaFactor);

    return float4(fragment_color, alpha);
}
