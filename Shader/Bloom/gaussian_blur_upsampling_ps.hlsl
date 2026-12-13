#include "bloom.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);

Texture2D downsampled_textures : register(t0);

float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float w, h;
    downsampled_textures.GetDimensions(w, h); // 合成元のサイズ
    float2 d = 1.0 / float2(w, h); // 合成元の１テクセル

    // kawase_blur_ps.hlsliでやった暈す処理をここでもう一度やる
    float3 c = 0;
    c += downsampled_textures.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, -d.y)).rgb;
    c += downsampled_textures.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, -d.y)).rgb;
    c += downsampled_textures.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, d.y)).rgb;
    c += downsampled_textures.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, d.y)).rgb;
    
    return float4(c * 0.25 * bloom_intensity, 1);
}
