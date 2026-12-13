#include "bloom.hlsli"

#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);

Texture2D hdr_color_buffer_texture : register(t0);
float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float4 sampled_color = hdr_color_buffer_texture.Sample(sampler_states[POINT], texcoord);

    // ここの時点でブルームを掛けてるからこの時点でmax関数を使う
    sampled_color.rgb = max(sampled_color.rgb, 0.0f);
    sampled_color.rgb = min(sampled_color.rgb, 10.0f);
#if 0
	return float4(step(bloom_extraction_threshold, dot(sampled_color.rgb, float3(0.299, 0.587, 0.114))) * sampled_color.rgb * effect_data.bloom_intensity, sampled_color.a);
#else	
    float brightness = max(sampled_color.r, max(sampled_color.g, sampled_color.b));
    float knee = 0.5f; // 閾値の手前のどこから効かせるか
    float t = smoothstep(bloom_extraction_threshold - knee, bloom_extraction_threshold, brightness);
    return float4(sampled_color.rgb * t, sampled_color.a);
#endif	
}
