#include "bloom.hlsli"
#define LINEAR_BORDER_BLACK 3
SamplerState sampler_states[5] : register(s0);

Texture2D small_tex : register(t0); // 1つ下の段（小さいやつ）
Texture2D large_tex : register(t1); // 今の段（大きいやつ）

float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float w, h;
    small_tex.GetDimensions(w, h);
    float2 d = 0.5f / float2(w, h); // 小さいほうの半テクセル
    
    // 四角の形を軽減するために縦横斜めの合計８点で計算する
    // テント型の8点(Dual Kawaseのアップサンプル)
    // 2倍の重みを掛けることでひし形と四角の中間が取れて角が柔らかくなる
    float3 c = 0;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x * 2,  0)).rgb;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2( d.x * 2,  0)).rgb;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2( 0, -d.y * 2)).rgb;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2( 0,  d.y * 2)).rgb;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x,  d.y)).rgb * 2;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2( d.x,  d.y)).rgb * 2;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, -d.y)).rgb * 2;
    c += small_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2( d.x, -d.y)).rgb * 2;
    c /= 12.0f;
    
    float3 large = large_tex.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord).rgb;
    
	return float4(large * 0.5f + c, 1.0f);
}