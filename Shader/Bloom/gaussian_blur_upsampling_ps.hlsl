#include "bloom.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);

static const uint downsampled_count = 5;
Texture2D downsampled_textures[downsampled_count] : register(t0);

float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float3 sampled_color = 0;
	[unroll]
    for (uint i = 0; i < downsampled_count; ++i)
    {
        float w, h;
        downsampled_textures[i].GetDimensions(w, h); // 合成元のサイズ
        float2 d = 1.0 / float2(w, h); // 合成元の１テクセル

        // kawase_blur_ps.hlsliでやった暈す処理をここでもう一度やる
        float3 c = 0;
        c += downsampled_textures[i].Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, -d.y)).rgb;
        c += downsampled_textures[i].Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, -d.y)).rgb;
        c += downsampled_textures[i].Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, d.y)).rgb;
        c += downsampled_textures[i].Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, d.y)).rgb;
        sampled_color += c * 0.25;
    }
    
    return float4(sampled_color * bloom_intensity, 1);
}
