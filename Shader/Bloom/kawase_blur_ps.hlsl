#include "bloom.hlsli"

SamplerState sampler_states[5] : register(s0);
#define LINEAR_BLACK 3
Texture2D src : register(t0);

cbuffer KAWASE_CONSTANT_BUFFER : register(b9)
{
    float kawase_offset; // 0, 1, 2, 3 ...をC++から渡す
    float3 kawase_pad;
}

float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float w, h;
    src.GetDimensions(w, h); // テクスチャサイズを取得
    float2 texel = 1.0f / float2(w, h); // 正規化をする
    float2 d = (kawase_offset + 0.5f) * texel; // 描画する位置を決める
    
    float3 c = 0;
    c += src.Sample(sampler_states[LINEAR_BLACK], texcoord + float2(-d.x, -d.y)).rgb; // 左上(-1, -1)
    c += src.Sample(sampler_states[LINEAR_BLACK], texcoord + float2( d.x, -d.y)).rgb; // 右上( 1, -1)
    c += src.Sample(sampler_states[LINEAR_BLACK], texcoord + float2(-d.x,  d.y)).rgb; // 左下(-1,  1)
    c += src.Sample(sampler_states[LINEAR_BLACK], texcoord + float2( d.x,  d.y)).rgb; // 右下( 1,  1)
    
	return float4(c * 0.25f, 1); // ４つの平均
}