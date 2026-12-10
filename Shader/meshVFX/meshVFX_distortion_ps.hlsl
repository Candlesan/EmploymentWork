#include "meshVFX.hlsli"

Texture2D spriteTexture : register(t0);
Texture2D noiseTexture : register(t1);
SamplerState spriteSampler : register(s0);

float4 main(VS_OUT pin) : SV_TARGET
{
    float2 noiseUV = pin.texcoord + noiseUvOffset;
    float2 dir = noiseTexture.Sample(spriteSampler, noiseUV).rg - 0.5f;
    
    float mask = spriteTexture.Sample(spriteSampler, pin.texcoord + uvOffset).a;
    mask *= pin.color.a;
    
    float edge = sin(pin.texcoord.y * 3.14159); // VÇÃí[Ç≈ 0 ê^ÇÒíÜÇ≈1
    float fade = pin.facing * edge;
    mask *= fade;
	
    return float4(dir * screenDistortionPower, 0, mask);
}