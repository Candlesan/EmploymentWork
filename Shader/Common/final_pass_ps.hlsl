#include "fullscreen_quad.hlsli"
#include "../bloom/bloom.hlsli"
#include "shading_functions.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);
Texture2D texture_maps[3] : register(t0); // t0:シーン t1:ブルーム t2:歪み

// トーンマッピング
float3 reinhard_tone_mapping(float3 color)
{
    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    float tone_mapped_luma = (luma * exposure) / (1. + luma * exposure);
    color *= tone_mapped_luma / max(luma, 1e-5);
    return color;
}

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 offset = texture_maps[2].Sample(sampler_states[POINT], pin.texcoord).rg; // 元画像
    float2 uv = pin.texcoord + offset; // 位置を決める
    
    // 値があったら歪ませる
    float4 color = texture_maps[0].Sample(sampler_states[LINEAR], uv); // LINEARにして滑らかにする
    float4 bloom = texture_maps[1].Sample(sampler_states[LINEAR], uv); // シーンだけずらすと光のにじみがガタつくからずらす

    float3 fragment_color = color.rgb + max(0, bloom.rgb);
    float alpha = color.a;

	// トーンマップ
    fragment_color = reinhard_tone_mapping(fragment_color);
    
    // sRGB空間へ
    fragment_color = pow(fragment_color, 1.0f / GammaFactor);

    return float4(fragment_color, alpha);
}
