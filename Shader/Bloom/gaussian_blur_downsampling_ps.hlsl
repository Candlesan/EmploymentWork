#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
#define LINEAR_BORDER_BLACK 3
#define LINEAR_BORDER_WHITE 4
SamplerState sampler_states[5] : register(s0);

Texture2D hdr_color_buffer_texture : register(t0);

float4 main(float4 position : SV_POSITION, float2 texcoord : TEXCOORD) : SV_TARGET
{
    float w, h; 
    hdr_color_buffer_texture.GetDimensions(w, h); // 縮小元のサイズ
    float2 d = 1.0f / float2(w, h); // 縮小元の１テクセル
    
    // 縮小後のピクセル中心 = 縮小元の角。
    // そこから1テクセル離れた4点も角なのでLINEARで1点につき2×2、4点で4×4テクセルの平均になる
    float3 c = 0;
    c += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, -d.y)).rgb;
    c += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, -d.y)).rgb;
    c += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(-d.x, d.y)).rgb;
    c += hdr_color_buffer_texture.Sample(sampler_states[LINEAR_BORDER_BLACK], texcoord + float2(d.x, d.y)).rgb;

    return float4(c * 0.25, 1);
}
