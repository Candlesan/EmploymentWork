#include "fullscreen_quad.hlsli"
#include "shading_functions.hlsli"
#include "../bloom/bloom.hlsli"
#include "../Fog/Fog.hlsli"
#include "../ColorFilter/ColorFilter.hlsli"
#include "../RadialBlur/RadialBlur.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);
Texture2D texture_maps[4] : register(t0); // t0:シーン t1:ブルーム t2:歪み t3:霧


float4 main(VS_OUT pin) : SV_TARGET
{
    float2 offset = texture_maps[2].Sample(sampler_states[POINT], pin.texcoord).rg; // 元画像
    float2 uv = pin.texcoord + offset; // 位置を決める
    
    // 値があったら歪ませる
    float4 color = CulcRadialBlur(texture_maps[0], sampler_states[LINEAR], uv); // LINEARにして滑らかにする    
    float4 bloom = texture_maps[1].Sample(sampler_states[LINEAR], uv); // シーンだけずらすと光のにじみがガタつくからずらす
    float depth = texture_maps[3].Sample(sampler_states[POINT], uv).r;
    
    float3 fragment_color = CulcFog(color.rgb, uv, depth);
    fragment_color += max(0, bloom.rgb);
    
    float alpha = color.a;

	// トーンマップ
    fragment_color = aces_fitted(fragment_color, exposure);
    
	// カラーフィルター
    fragment_color = colorFilter(fragment_color);
    
    // sRGB空間へ
    fragment_color = pow(fragment_color, 1.0f / GammaFactor);

    return float4(fragment_color, alpha);
}
